// ORION Media Center - Tests: a cover's way from the Library design through the shell to a texture.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/shell.hpp"
#include "concept_fixture.hpp"
#include "fake_textures.hpp"
#include "library/emulators.hpp"
#include "library/pictures.hpp"
#include "orion/prefs.hpp"
#include "picture_files.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

namespace
{

namespace fs = std::filesystem;
using hui::library::Title;

constexpr std::uint32_t kColours[] = {0xc02020, 0x20c040, 0x2040c0};
constexpr std::uint32_t kAmber = 0xffc45c;

// The app's frame without OpenGL: the shell and its one design (ORION's
// library), library::Pictures with textures that are only counted, and the
// calls in the order src/main.cpp makes them. The library is the invented one
// of tests/fixtures with RetroArch's three games, each with a cover of a
// colour of its own.
class LibraryPictures : public hui::testing::ConceptFixture
{
  protected:
    void SetUp() override
    {
        root_ =
            fs::path(::testing::TempDir()) / ("hui-library-pictures-" + std::to_string(::getpid()));
        fs::remove_all(root_);
        fs::create_directories(root_ / "data");
        const std::string base = std::string(HUI_SOURCE_DIR) + "/tests/fixtures";
        hui::library::ScanOptions options;
        options.roots = {base + "/library/homebrew", base + "/retroarch/homebrew"};
        options.icon_cache = base + "/library/icon-cache";
        library_.titles = hui::library::scan(options);
        for (const Title &title : std::vector<Title>(library_.titles))
        {
            if (hui::library::is_retroarch(title))
                library_.emulator = hui::library::scan_retroarch(title, &library_.titles);
        }
        library_.scanned = true;
        int game = 0;
        for (std::size_t i = 0; i < library_.titles.size(); ++i)
        {
            Title &title = library_.titles[i];
            if (!title.is_rom())
                continue;
            ASSERT_LT(game, 3);
            colours_[title.id] = kColours[game];
            title.icon = hui::testing::write_picture(
                root_ / "covers" / (std::to_string(game) + ".tga"), 2, 2, kColours[game]);
            (title.system == "Nintendo - Nintendo DS" ? ds_ : gba_).push_back(i);
            ++game;
        }
        ASSERT_EQ(ds_.size(), 1u);
        ASSERT_EQ(gba_.size(), 2u);
    }
    void TearDown() override
    {
        fs::remove_all(root_);
    }

    // One frame, as the app runs it: the designs, then the pictures they
    // want, then the pictures that were downloaded meanwhile; and what the
    // design draws after all that. No texture it draws may be gone.
    void step(hui::app::Shell &shell, hui::library::Pictures &pictures,
              const hui::InputFrame &input)
    {
        shell.update(input, 1.0f / 60.0f);
        pictures.update(shell.take_picture_wishes());
        pictures.icons_downloaded(std::exchange(downloaded_, {}));
        frame_.reset();
        shell.concept_at(shell.current()).draw(frame_);
        drawn_.clear();
        for (const hui::gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (const hui::gfx::Run &run : list->runs())
            {
                if (run.texture <= 1000)
                    continue; // a font's, or none: the textures made here start after that
                drawn_.push_back(run.texture);
                EXPECT_TRUE(textures_.live(run.texture))
                    << "texture " << run.texture << " is drawn, and gone (frame " << frames_ << ")";
            }
        }
        EXPECT_EQ(textures_.bad_frees, 0);
        ++frames_;
    }
    // An input, then half a second of frames.
    void send(hui::app::Shell &shell, hui::library::Pictures &pictures,
              const hui::InputFrame &input)
    {
        step(shell, pictures, input);
        for (int i = 0; i < 30; ++i)
            step(shell, pictures, idle());
    }
    Title &game(std::size_t place)
    {
        return library_.titles[place];
    }
    // The colour of the cover a game shows; 0 for none.
    std::uint32_t cover(std::size_t place)
    {
        return textures_.made(game(place).texture).colour;
    }
    // Whether the last frame drew a texture, and a game's cover.
    bool drew_texture(std::uint32_t texture) const
    {
        return texture != 0 && std::find(drawn_.begin(), drawn_.end(), texture) != drawn_.end();
    }
    bool drew(std::size_t place)
    {
        return drew_texture(game(place).texture);
    }
    // The library's settings as the player left them, in a folder of this test's.
    void keep(const hui::orion::LibraryPrefs &prefs)
    {
        const std::string state = (root_ / "state").string();
        ASSERT_TRUE(hui::save::ensure_directory(state));
        ASSERT_TRUE(hui::orion::save_prefs(state, prefs));
        library_.state_dir = state;
    }
    // The console's titles (no games for an emulator), by their places.
    std::vector<std::size_t> apps() const
    {
        std::vector<std::size_t> places;
        for (std::size_t i = 0; i < library_.titles.size(); ++i)
        {
            if (!library_.titles[i].is_rom())
                places.push_back(i);
        }
        return places;
    }

    fs::path root_;
    hui::testing::FakeTextures textures_;
    std::map<std::string, std::uint32_t> colours_;
    std::vector<std::size_t> ds_;
    std::vector<std::size_t> gba_;
    std::vector<std::pair<std::string, std::string>> downloaded_;
    std::vector<std::uint32_t> drawn_;
    int frames_ = 0;
};

// With room for one cover: the ones in view come and stay, the ones left
// behind go, and they are asked for again when their shelf is back.
TEST_F(LibraryPictures, CoversComeWithTheirShelfAndGoWhenItIsLeft)
{
    hui::app::Shell shell(fonts_, catalog_, library_, (root_ / "data").string(), 0,
                          hui::app::orion_registry());
    ASSERT_EQ(shell.concept_count(), 1u);
    hui::library::Pictures::Options options;
    options.max_covers = 1;
    options.uploads = 1; // the covers of one shelf come on frames of their own
    hui::library::Pictures pictures(library_, textures_, options);
    pictures.titles_joined();
    send(shell, pictures, idle());
    // All: the console's titles show their icons; no game's cover is wanted.
    const std::size_t icons = textures_.count();
    EXPECT_GT(icons, 0u);
    EXPECT_FALSE(drawn_.empty());
    for (const std::size_t place : {ds_[0], gba_[0], gba_[1]})
        EXPECT_EQ(game(place).texture, 0u);

    // Emulators opens on DS.
    for (int i = 0; i < 5; ++i)
        send(shell, pictures, press(hui::Action::page_next));
    EXPECT_EQ(cover(ds_[0]), colours_[game(ds_[0]).id]);
    EXPECT_TRUE(drew(ds_[0]));
    EXPECT_EQ(game(gba_[0]).texture, 0u);
    EXPECT_EQ(library_.covers_let_go, 0);

    // R2, GBA: its two covers are in view and both stay, over the limit,
    // the first while the second is made; the DS cover goes.
    send(shell, pictures, press(hui::Action::jump_next));
    for (const std::size_t place : gba_)
    {
        EXPECT_EQ(cover(place), colours_[game(place).id]);
        EXPECT_TRUE(drew(place));
    }
    EXPECT_EQ(game(ds_[0]).texture, 0u);
    EXPECT_EQ(library_.covers_let_go, 1);
    EXPECT_EQ(textures_.count(), icons + 2);

    // L2, DS again: its cover is asked for again and comes back.
    send(shell, pictures, press(hui::Action::jump_prev));
    EXPECT_EQ(cover(ds_[0]), colours_[game(ds_[0]).id]);
    EXPECT_TRUE(drew(ds_[0]));
    for (const std::size_t place : gba_)
        EXPECT_EQ(game(place).texture, 0u);
    EXPECT_EQ(library_.covers_let_go, 2);
    EXPECT_EQ(textures_.count(), icons + 1);
}

// A picture downloaded for a cover on screen takes its place. The frame
// that learns of it still draws the old one, which must be there for it.
TEST_F(LibraryPictures, ADownloadedCoverReplacesTheOneOnScreen)
{
    hui::app::Shell shell(fonts_, catalog_, library_, (root_ / "data").string(), 0,
                          hui::app::orion_registry());
    hui::library::Pictures pictures(library_, textures_, {});
    pictures.titles_joined();
    for (int i = 0; i < 5; ++i)
        send(shell, pictures, press(hui::Action::page_next));
    ASSERT_TRUE(drew(ds_[0]));
    const std::uint32_t old = game(ds_[0]).texture;
    const std::string id = game(ds_[0]).id;
    downloaded_.emplace_back(
        id, hui::testing::write_picture(root_ / "art" / "sharper.tga", 4, 4, kAmber));
    step(shell, pictures, idle());
    // Off its title, and drawn this once more.
    EXPECT_EQ(game(ds_[0]).texture, 0u);
    EXPECT_NE(std::find(drawn_.begin(), drawn_.end(), old), drawn_.end());
    send(shell, pictures, idle());
    EXPECT_EQ(cover(ds_[0]), kAmber);
    EXPECT_TRUE(drew(ds_[0]));
    EXPECT_FALSE(textures_.live(old));
    EXPECT_EQ(std::find(drawn_.begin(), drawn_.end(), old), drawn_.end());
}

// Cases view: the cases near the focus get sharp copies of their pictures
// and, as 3D cases, their full covers; another shelf lets them go.
TEST_F(LibraryPictures, CasesGetSharpCopiesAndFullCovers)
{
    hui::orion::LibraryPrefs prefs;
    prefs.view = "cases";
    prefs.cases_3d = true;
    keep(prefs);
    const std::vector<std::size_t> shown = apps();
    ASSERT_GE(shown.size(), 2u);
    // The titles with a picture of their own; one of them with a full cover.
    std::size_t with_full = library_.titles.size();
    for (const std::size_t place : shown)
    {
        if (!game(place).icon.empty() && with_full == library_.titles.size())
            with_full = place;
    }
    ASSERT_LT(with_full, library_.titles.size());
    game(with_full).full_cover =
        hui::testing::write_picture(root_ / "full" / "cover.tga", 16, 8, kAmber);
    hui::app::Shell shell(fonts_, catalog_, library_, (root_ / "data").string(), 0,
                          hui::app::orion_registry());
    hui::library::Pictures pictures(library_, textures_, {});
    pictures.titles_joined();
    send(shell, pictures, idle());
    int sharp = 0;
    for (const std::size_t place : shown)
        sharp += game(place).sharp_texture != 0 ? 1 : 0;
    EXPECT_GT(sharp, 0);
    EXPECT_NE(game(with_full).sharp_texture, 0u);
    EXPECT_EQ(textures_.made(game(with_full).full_texture).colour, kAmber);
    EXPECT_EQ(game(with_full).full_width, 16);
    // The Emulators shelf: the DS game's case is the one shown now.
    for (int i = 0; i < 5; ++i)
        send(shell, pictures, press(hui::Action::page_next));
    for (const std::size_t place : shown)
    {
        EXPECT_EQ(game(place).sharp_texture, 0u) << game(place).id;
        EXPECT_EQ(game(place).full_texture, 0u) << game(place).id;
    }
    EXPECT_EQ(textures_.made(game(ds_[0]).sharp_texture).colour, colours_[game(ds_[0]).id]);
    EXPECT_FALSE(game(with_full).full_cover.empty());
}

// A tab given wide covers: its titles wear the wide copies of their
// home-screen pictures once those are made, and let them go with the tab.
TEST_F(LibraryPictures, AWideTabWearsItsWideCopies)
{
    hui::orion::LibraryPrefs prefs;
    prefs.set_tab_cover("all", hui::orion::CoverShape::landscape);
    keep(prefs);
    const std::vector<std::size_t> shown = apps();
    ASSERT_FALSE(shown.empty());
    for (const std::size_t place : shown)
        hui::testing::write_picture(root_ / "state" / "wide" / (game(place).id + ".tga"), 16, 9,
                                    kAmber);
    hui::app::Shell shell(fonts_, catalog_, library_, (root_ / "data").string(), 0,
                          hui::app::orion_registry());
    hui::library::Pictures pictures(library_, textures_, {});
    pictures.titles_joined();
    send(shell, pictures, idle());
    for (const std::size_t place : shown)
    {
        EXPECT_EQ(textures_.made(game(place).wide_texture).colour, kAmber) << game(place).id;
        EXPECT_TRUE(drew_texture(game(place).wide_texture)) << game(place).id;
    }
    // Games, a tab with square covers.
    send(shell, pictures, press(hui::Action::page_next));
    for (const std::size_t place : shown)
        EXPECT_EQ(game(place).wide_texture, 0u) << game(place).id;
    // And back: they come again.
    send(shell, pictures, press(hui::Action::page_prev));
    for (const std::size_t place : shown)
        EXPECT_TRUE(drew_texture(game(place).wide_texture)) << game(place).id;
}

} // namespace
