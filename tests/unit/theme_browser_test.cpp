// ORION Media Center - Tests: the theme browser's index, requests and the themes it installs.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/theme_browser.hpp"

#include "core/save_file.hpp"
#include "orion/theme_file.hpp"

#include <chrono>
#include <filesystem>
#include <gtest/gtest.h>
#include <thread>

#ifndef HUI_SOURCE_DIR
#define HUI_SOURCE_DIR "."
#endif

namespace hui
{
namespace
{

namespace fs = std::filesystem;

const char *const kTheme = "name = Deep Tide\nauthor = someone\nextends = orion\n"
                           "[palette]\naccent = #b6f36a\n";

bool wait_for(orion::ThemeCatalogue &catalogue)
{
    for (int i = 0; i < 2000; ++i)
    {
        if (catalogue.take_finished())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

TEST(ThemeBrowser, FileNamesAreOneFolderDeep)
{
    EXPECT_TRUE(orion::theme_file_name_ok("deep-tide.theme"));
    EXPECT_TRUE(orion::theme_file_name_ok("a1.theme"));
    EXPECT_FALSE(orion::theme_file_name_ok(".theme"));
    EXPECT_FALSE(orion::theme_file_name_ok("deep-tide.json"));
    EXPECT_FALSE(orion::theme_file_name_ok("Deep.theme"));
    EXPECT_FALSE(orion::theme_file_name_ok("../deep.theme"));
    EXPECT_FALSE(orion::theme_file_name_ok("a/b.theme"));
    EXPECT_FALSE(orion::theme_file_name_ok("a.b.theme"));
    EXPECT_FALSE(orion::theme_file_name_ok("a b.theme"));
    EXPECT_FALSE(orion::theme_file_name_ok(std::string(41, 'a') + ".theme"));
}

TEST(ThemeBrowser, ReadsTheIndexAndLeavesOutWhatIsNotATheme)
{
    const auto themes = orion::parse_theme_index("# file\tname\tauthor\tdescription\n"
                                                 "deep-tide.theme\tDeep Tide\tsomeone\tTeal\r\n"
                                                 "\n"
                                                 "../evil.theme\tEvil\tx\ty\n"
                                                 "no-name.theme\t\tx\ty\n"
                                                 "deep-tide.theme\tAgain\tx\ty\n"
                                                 "bare.theme\tBare");
    ASSERT_EQ(themes.size(), 2u);
    EXPECT_EQ(themes[0].file, "deep-tide.theme");
    EXPECT_EQ(themes[0].name, "Deep Tide");
    EXPECT_EQ(themes[0].author, "someone");
    EXPECT_EQ(themes[0].description, "Teal");
    EXPECT_EQ(themes[1].file, "bare.theme");
    EXPECT_EQ(themes[1].name, "Bare");
    EXPECT_TRUE(themes[1].author.empty());
    EXPECT_TRUE(orion::parse_theme_index("").empty());
}

// The list's tool counts letters, 120 to a text: so does ORION, or one of
// them ended in half a letter.
TEST(ThemeBrowser, ALongTextEndsAtALetter)
{
    std::string said;
    for (int i = 0; i < 120; ++i)
        said += "\u00e9";
    const auto themes = orion::parse_theme_index("a.theme\tA\tsomeone\t" + said +
                                                 "\nb.theme\tB\tsomeone\tx" + said + "\n");
    ASSERT_EQ(themes.size(), 2u);
    EXPECT_EQ(themes[0].description, said);
    EXPECT_EQ(themes[1].description, "x" + said.substr(0, said.size() - 2));
}

TEST(ThemeBrowser, ListsThenFetchesOnlyWhatTheListNames)
{
    std::vector<std::string> asked;
    orion::ThemeCatalogue catalogue(
        [&](const std::string &url, std::size_t, std::string *body, std::string *error)
        {
            asked.push_back(url);
            if (url == "feed/index.tsv")
                *body = "deep-tide.theme\tDeep Tide\tsomeone\tTeal\n";
            else if (url == "feed/deep-tide.theme")
                *body = kTheme;
            else
            {
                *error = "404";
                return false;
            }
            return true;
        });
    catalogue.set_source("feed/");
    EXPECT_FALSE(catalogue.fetch("deep-tide.theme")); // nothing listed yet
    ASSERT_TRUE(catalogue.list());
    ASSERT_TRUE(wait_for(catalogue));
    EXPECT_EQ(catalogue.state(), orion::ThemeCatalogue::State::listed);
    ASSERT_EQ(catalogue.themes().size(), 1u);
    EXPECT_FALSE(catalogue.fetch("other.theme"));
    EXPECT_FALSE(catalogue.fetch("../index.tsv"));
    ASSERT_TRUE(catalogue.fetch("deep-tide.theme"));
    ASSERT_TRUE(wait_for(catalogue));
    EXPECT_EQ(catalogue.state(), orion::ThemeCatalogue::State::fetched);
    EXPECT_EQ(catalogue.file(), "deep-tide.theme");
    EXPECT_EQ(catalogue.text(), kTheme);
    EXPECT_EQ(asked, (std::vector<std::string>{"feed/index.tsv", "feed/deep-tide.theme"}));
}

TEST(ThemeBrowser, AFailedRequestSaysWhyAndKeepsTheList)
{
    bool answer = true;
    orion::ThemeCatalogue catalogue(
        [&](const std::string &, std::size_t, std::string *body, std::string *error)
        {
            if (answer)
                *body = "deep-tide.theme\tDeep Tide\n";
            else
                *error = "no network";
            return answer;
        });
    ASSERT_TRUE(catalogue.list());
    ASSERT_TRUE(wait_for(catalogue));
    answer = false;
    ASSERT_TRUE(catalogue.list());
    ASSERT_TRUE(wait_for(catalogue));
    EXPECT_EQ(catalogue.state(), orion::ThemeCatalogue::State::failed);
    EXPECT_EQ(catalogue.error(), "no network");
    EXPECT_EQ(catalogue.themes().size(), 1u);
    EXPECT_TRUE(catalogue.file().empty());
}

class ThemeInstall : public testing::Test
{
  protected:
    void SetUp() override
    {
        root_ = fs::temp_directory_path() /
                ("hui-theme-install-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        fs::remove_all(root_);
        fs::create_directories(root_);
        themes_.load("", (root_ / "themes").string());
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }
    fs::path root_;
    orion::ThemeLibrary themes_;
};

TEST_F(ThemeInstall, KeepsTheFileAndAddsTheTheme)
{
    std::string id;
    std::string error;
    const std::size_t before = themes_.size();
    ASSERT_TRUE(themes_.install_user_theme("deep-tide.theme", kTheme, &id, &error)) << error;
    EXPECT_EQ(id, "deep-tide");
    ASSERT_NE(themes_.find("deep-tide"), nullptr);
    EXPECT_TRUE(themes_.find("deep-tide")->user);
    EXPECT_EQ(themes_.find("deep-tide")->author, "someone");
    EXPECT_EQ(themes_.size(), before + 1);
    std::string kept;
    ASSERT_TRUE(save::read_file((root_ / "themes" / "deep-tide.theme").string(), &kept, 1u << 16));
    EXPECT_EQ(kept, kTheme);
    // Fetched again, it takes the first one's place.
    ASSERT_TRUE(themes_.install_user_theme("deep-tide.theme", kTheme, &id, &error)) << error;
    EXPECT_EQ(themes_.size(), before + 1);
    // And it is there after a restart.
    orion::ThemeLibrary again;
    again.load("", (root_ / "themes").string());
    EXPECT_NE(again.find("deep-tide"), nullptr);
    EXPECT_TRUE(again.problems().empty());
}

TEST_F(ThemeInstall, TriesAThemeOnWithoutKeepingIt)
{
    std::string id;
    std::string error;
    const std::size_t before = themes_.size();
    ASSERT_TRUE(themes_.preview_theme("deep-tide.theme", kTheme, &id, &error)) << error;
    EXPECT_EQ(id, "deep-tide");
    ASSERT_NE(themes_.find("deep-tide"), nullptr);
    EXPECT_EQ(themes_.find("deep-tide")->author, "someone");
    // Not listed, not kept, and nothing written.
    EXPECT_EQ(themes_.size(), before);
    EXPECT_FALSE(themes_.kept("deep-tide"));
    EXPECT_FALSE(fs::exists(root_ / "themes" / "deep-tide.theme"));
    // What cannot be worn leaves the one tried on in place.
    EXPECT_FALSE(themes_.preview_theme("orion.theme", "name = ORION\n", &id, &error));
    EXPECT_FALSE(themes_.preview_theme("other.theme", kTheme, &id, &error));
    EXPECT_NE(themes_.find("deep-tide"), nullptr);
    themes_.end_preview();
    EXPECT_EQ(themes_.find("deep-tide"), nullptr);
    // Kept, it is no longer a preview.
    ASSERT_TRUE(themes_.preview_theme("deep-tide.theme", kTheme, &id, &error)) << error;
    ASSERT_TRUE(themes_.install_user_theme("deep-tide.theme", kTheme, &id, &error)) << error;
    EXPECT_EQ(themes_.size(), before + 1);
    EXPECT_TRUE(themes_.kept("deep-tide"));
    themes_.end_preview();
    EXPECT_NE(themes_.find("deep-tide"), nullptr);
    // Tried on again, it is still the one kept; a theme ORION ships is not
    // one of the player's.
    ASSERT_TRUE(themes_.preview_theme("deep-tide.theme", kTheme, &id, &error)) << error;
    EXPECT_TRUE(themes_.kept("deep-tide"));
    EXPECT_FALSE(themes_.kept("orion"));
    EXPECT_FALSE(themes_.kept("no-such-theme"));
}

TEST_F(ThemeInstall, RefusesWhatIsNotAThemeOrTakesAnothersPlace)
{
    std::string id;
    std::string error;
    EXPECT_FALSE(themes_.install_user_theme("../deep-tide.theme", kTheme, &id, &error));
    EXPECT_FALSE(themes_.install_user_theme("deep-tide.theme", "<html>404</html>", &id, &error));
    EXPECT_FALSE(error.empty());
    // The id must be the file's name: a file cannot stand in for another theme.
    EXPECT_FALSE(themes_.install_user_theme("other.theme", kTheme, &id, &error));
    // A built-in theme's id is taken.
    EXPECT_FALSE(themes_.install_user_theme("orion.theme", "name = ORION\n", &id, &error));
    // So is the id of a theme the player made themself.
    orion::ThemeFile mine = *themes_.find("orion");
    mine.id = "deep-tide";
    mine.name = "Mine";
    ASSERT_TRUE(themes_.save_user_theme(mine, &error)) << error;
    EXPECT_FALSE(themes_.install_user_theme("deep-tide.theme", kTheme, &id, &error));
    EXPECT_EQ(error, "a theme of yours is already called “deep-tide”");
    EXPECT_EQ(themes_.find("deep-tide")->name, "Mine");
    EXPECT_FALSE(fs::exists(root_ / "themes" / "deep-tide.theme"));
}

// A look is saved as a theme under a name of the player's: no theme that is
// there is lost to it, but for the one of that very name.
TEST_F(ThemeInstall, ANewThemeTakesNoOthersPlace)
{
    const std::string folder = (root_ / "themes").string();
    const auto save = [&](std::string_view typed)
    {
        const orion::ThemeLibrary::Naming naming = themes_.naming_for(typed, "My theme");
        orion::ThemeFile file = *themes_.find("orion");
        file.id = naming.id;
        file.name = naming.name;
        std::string error;
        EXPECT_TRUE(themes_.save_user_theme(std::move(file), &error)) << typed << ": " << error;
        return naming.id + " | " + naming.name;
    };
    EXPECT_EQ(save("Sea Blue"), "sea-blue | Sea Blue");
    EXPECT_EQ(save("Sea blue!"), "sea-blue-2 | Sea blue!");
    EXPECT_EQ(save("sea blue"), "sea-blue-3 | sea blue");
    // A name typed again saves over its own.
    EXPECT_EQ(save("Sea blue!"), "sea-blue-2 | Sea blue!");
    EXPECT_EQ(save("Sea Blue"), "sea-blue | Sea Blue");
    // Unnamed ones never do: each is told from the last by its number.
    EXPECT_EQ(save(""), "my-theme | My theme");
    EXPECT_EQ(save(""), "my-theme-2 | My theme 2");
    EXPECT_EQ(save(""), "my-theme-3 | My theme 3");
    // Letters no file is named with: the names stay apart all the same.
    EXPECT_EQ(save("Ő"), "my-theme-4 | Ő");
    EXPECT_EQ(save("É"), "my-theme-5 | É");
    EXPECT_EQ(save("Ő"), "my-theme-4 | Ő");
    // A theme of ORION's, and one that was fetched, stay what they are.
    EXPECT_EQ(save("ORION"), "orion-2 | ORION");
    std::string id;
    std::string error;
    ASSERT_TRUE(themes_.install_user_theme("deep-tide.theme", kTheme, &id, &error)) << error;
    const std::string fetched = themes_.find(id)->name;
    EXPECT_EQ(save(fetched), "deep-tide-2 | " + fetched);
    EXPECT_EQ(themes_.find("deep-tide")->path, folder + "/deep-tide.theme");
    // They are all there when ORION opens again, and none is skipped.
    orion::ThemeLibrary again;
    again.load("", folder);
    EXPECT_TRUE(again.problems().empty());
    EXPECT_EQ(again.size(), themes_.size());
    for (const char *one :
         {"sea-blue", "sea-blue-2", "sea-blue-3", "my-theme", "my-theme-2", "my-theme-3",
          "my-theme-4", "my-theme-5", "orion-2", "deep-tide", "deep-tide-2"})
        EXPECT_TRUE(again.kept(one)) << one;
}

// Past the number of themes ORION reads, another would be gone the next time.
TEST_F(ThemeInstall, NoMoreAreSavedThanAreRead)
{
    std::string error;
    orion::ThemeFile file = *themes_.find("orion");
    int saved = 0;
    for (int i = 0; i < 200; ++i)
    {
        file.id = "mine-" + std::to_string(i);
        file.name = "Mine " + std::to_string(i);
        if (!themes_.save_user_theme(file, &error))
            break;
        ++saved;
    }
    EXPECT_EQ(error, "ORION keeps at most 128 themes");
    EXPECT_EQ(themes_.size(), 128u);
    // One of them can still be saved over.
    file.id = "mine-3";
    EXPECT_TRUE(themes_.save_user_theme(file, &error)) << error;
    orion::ThemeLibrary again;
    again.load("", (root_ / "themes").string());
    EXPECT_TRUE(again.problems().empty());
    EXPECT_TRUE(again.kept("mine-" + std::to_string(saved - 1)));
}

// Every theme in the repository's themes/ folder is one ORION can wear, is
// named for its file, takes no built-in theme's id and is in the index as it
// describes itself: what a pull request adding a theme has to pass.
TEST(SharedThemes, EveryThemeInTheFolderInstallsAndIsIndexed)
{
    const fs::path folder = fs::path(HUI_SOURCE_DIR) / "themes";
    const fs::path user = fs::temp_directory_path() / "hui-shared-themes";
    fs::remove_all(user);
    orion::ThemeLibrary themes;
    themes.load(std::string(HUI_SOURCE_DIR) + "/assets/themes", user.string());
    ASSERT_NE(themes.find("orion"), nullptr);
    std::string index_text;
    ASSERT_TRUE(save::read_file((folder / "index.tsv").string(), &index_text, 1u << 18));
    const std::vector<orion::SharedTheme> index = orion::parse_theme_index(index_text);
    std::size_t count = 0;
    for (const fs::directory_entry &entry : fs::directory_iterator(folder))
    {
        if (entry.path().extension() != ".theme")
            continue;
        ++count;
        const std::string name = entry.path().filename().string();
        SCOPED_TRACE(name);
        std::string text;
        ASSERT_TRUE(save::read_file(entry.path().string(), &text, 64u << 10)) << "over 64 KiB";
        std::string id;
        std::string error;
        ASSERT_TRUE(themes.install_user_theme(name, text, &id, &error)) << error;
        const orion::ThemeFile *file = themes.find(id);
        ASSERT_NE(file, nullptr);
        EXPECT_FALSE(file->author.empty()) << "a shared theme names its author";
        EXPECT_FALSE(file->description.empty()) << "a shared theme describes itself";
        const auto listed =
            std::find_if(index.begin(), index.end(),
                         [&](const orion::SharedTheme &t) { return t.file == name; });
        ASSERT_NE(listed, index.end()) << "run python3 tools/gen-theme-index.py";
        EXPECT_EQ(listed->name, file->name);
        EXPECT_EQ(listed->author, file->author);
        EXPECT_EQ(listed->description, file->description);
    }
    EXPECT_GE(count, 4u);
    EXPECT_EQ(index.size(), count) << "the index lists a theme that is not there";
    fs::remove_all(user);
}

} // namespace
} // namespace hui
