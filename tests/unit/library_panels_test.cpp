// ORION Media Center - Tests: the library's glass, its bars and its notes, in every theme.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library_scenes.hpp"
#include "reading.hpp"

#include "ui/theme.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace
{

using hui::Action;
using hui::InputFrame;
using hui::gfx::Color;
using hui::gfx::Instance;
using hui::gfx::Rect;
using hui::testing::FrameReader;

// The bar of the hints at the foot of the screen: how long it is depends on
// the hints, where it ends does not.
constexpr float kBarTop = 972.0f;
constexpr float kBarHeight = 76.0f;
constexpr float kBarRight = 1854.0f;

class LibraryPanels : public hui::testing::LibraryScenes,
                      public ::testing::WithParamInterface<const char *>
{
  protected:
    // A shape of the frame, and the part of the screen it can show on.
    struct Drawn
    {
        Instance shape;
        Rect clip;
    };

    void SetUp() override
    {
        LibraryScenes::SetUp();
        library_.themes_dir = std::string(HUI_SOURCE_DIR) + "/assets/themes";
        wear();
    }

    // The theme of this run, its bars its own or as named.
    void wear(const std::string &plates = "")
    {
        const std::string bars = plates.empty() ? "" : R"(, "plates": ")" + plates + "\"";
        ASSERT_TRUE(
            hui::save::write_atomic(dir_ + "/theme.json",
                                    std::string(R"({"base": ")") + GetParam() + "\"" + bars + "}")
                .empty());
    }
    static const hui::ui::Theme &theme()
    {
        const auto found = std::find_if(hui::ui::themes().begin(), hui::ui::themes().end(),
                                        [](const hui::ui::Theme &one)
                                        { return one.id == std::string(GetParam()); });
        EXPECT_NE(found, hui::ui::themes().end()) << GetParam();
        return *found;
    }
    // The library as it is once it has come in.
    std::unique_ptr<hui::app::Concept> shown(const hui::orion::LibraryPrefs &prefs = {})
    {
        auto design = show(prefs);
        send(*design, idle(), 2.0f);
        return design;
    }
    // Which leaves a note. The menu is in capitals where the theme's are.
    void hide_the_title(hui::app::Concept &design)
    {
        send(design, press(Action::menu));
        const std::string entry = "Hide this title";
        const std::vector<MenuRow> rows = menu_rows(design);
        const bool written = std::any_of(rows.begin(), rows.end(),
                                         [&](const MenuRow &row) { return row.label == entry; });
        pick(design, written ? entry : hui::ui::upper(entry));
    }
    // Its panels are not ORION's glass: a hard shadow, a bevel, pixels, pen
    // strokes, cut corners.
    static bool built_apart()
    {
        const std::string id = GetParam();
        return id == "brutal" || id == "classic" || id == "hazard" || id == "pixel" ||
               id == "sketch";
    }

    // Every shape of the screen in the order they are laid on one another.
    std::vector<Drawn> drawn(const hui::app::Concept &design)
    {
        frame_.reset();
        design.draw(frame_);
        std::vector<Drawn> all;
        for (const hui::gfx::DrawList *list : {&frame_.scene, &frame_.overlay})
        {
            for (const hui::gfx::Run &run : list->runs())
            {
                if (run.mesh)
                    continue;
                const Rect clip = run.clipped ? run.clip
                                              : Rect{0.0f, 0.0f, hui::gfx::kVirtualWidth,
                                                     hui::gfx::kVirtualHeight};
                for (std::uint32_t i = run.first; i < run.first + run.count; ++i)
                    all.push_back({list->instances()[i], clip});
            }
        }
        return all;
    }
    // The light that falls on glass: white at the top, gone at the foot.
    static bool gloss(const Instance &shape)
    {
        const auto white = [](const float *color)
        { return color[0] == 1.0f && color[1] == 1.0f && color[2] == 1.0f; };
        return static_cast<hui::gfx::Shape>(static_cast<int>(shape.params[3])) ==
                   hui::gfx::Shape::rounded_rect &&
               shape.params[1] == 0.0f && shape.extra[1] == 0.0f && white(shape.color_top) &&
               white(shape.color_bottom) && shape.color_top[3] > 0.0f &&
               shape.color_top[3] <= 0.141f && shape.color_bottom[3] == 0.0f &&
               shape.rect[2] > 200.0f && shape.rect[3] < 100.0f;
    }
    static bool same(float a, float b)
    {
        return std::fabs(a - b) < 0.05f;
    }
    // Shape `at` lies on one drawn before it that is as large, has the same
    // corners and shows wherever it does.
    static bool on_its_like(const std::vector<Drawn> &all, std::size_t at)
    {
        const Drawn &top = all[at];
        for (std::size_t i = 0; i < at; ++i)
        {
            const Drawn &under = all[i];
            const auto kind = static_cast<hui::gfx::Shape>(static_cast<int>(under.shape.params[3]));
            if (kind != hui::gfx::Shape::rounded_rect ||
                !same(under.shape.rect[0], top.shape.rect[0]) ||
                !same(under.shape.rect[1], top.shape.rect[1]) ||
                !same(under.shape.rect[2], top.shape.rect[2]) ||
                !same(under.shape.rect[3], top.shape.rect[3]) ||
                !same(under.shape.params[0], top.shape.params[0]))
                continue;
            const float left = std::max(top.clip.x, top.shape.rect[0]);
            const float right =
                std::min(top.clip.x + top.clip.w, top.shape.rect[0] + top.shape.rect[2]);
            if (left >= under.clip.x - 0.05f && right <= under.clip.x + under.clip.w + 0.05f)
                return true;
        }
        return false;
    }
    // How many patches of gloss there are, each on a panel of its own size.
    int glosses(const hui::app::Concept &design)
    {
        const std::vector<Drawn> all = drawn(design);
        int count = 0;
        for (std::size_t i = 0; i < all.size(); ++i)
        {
            if (!gloss(all[i].shape))
                continue;
            ++count;
            const float *r = all[i].shape.rect;
            EXPECT_TRUE(on_its_like(all, i))
                << "a gloss at " << r[0] << ", " << r[1] << ", " << r[2] << " x " << r[3];
        }
        return count;
    }
    static bool alike(Color a, Color b)
    {
        return std::fabs(a.r - b.r) < 0.02f && std::fabs(a.g - b.g) < 0.02f &&
               std::fabs(a.b - b.b) < 0.02f;
    }
};

// Where the sort and view pickers begin, under the header's first line; a
// pen's strokes start a little above that.
constexpr float kPickersTop = 127.0f;

class LibraryOwnPanels : public LibraryPanels
{
};

// The gloss ORION lays on its glass ends where the glass does: it stood out
// round the tabs, out of a panel's cut corners, and beside a row of tabs
// longer than its place. A theme that builds its panels otherwise has none.
TEST_P(LibraryPanels, TheGlossEndsWhereItsPanelDoes)
{
    const bool plain = std::string(GetParam()) == "orion"; // its tabs and hints lie on the page
    const int bars = plain || built_apart() ? 0 : 2;
    const int tabs = plain || built_apart() ? 0 : 1;
    const int note = built_apart() ? 0 : 1;
    auto design = shown();
    EXPECT_EQ(glosses(*design), bars + tabs);
    hide_the_title(*design);
    ASSERT_TRUE(shows(*design, "Ciel Ouvert")) << screen(*design);
    EXPECT_EQ(glosses(*design), bars + tabs + note);

    // Every system a tab of its own, and the last of them chosen.
    hui::orion::LibraryPrefs prefs;
    prefs.group_systems = false;
    design = shown(prefs);
    EXPECT_EQ(glosses(*design), bars + tabs);
    for (int tab = 0; tab < 9; ++tab)
        send(*design, press(Action::page_next));
    EXPECT_EQ(glosses(*design), bars + tabs);
}

// A panel of such a theme is the theme's: one colour from top to bottom, in
// the theme's line. It had a white one, and a shadow and a gloss with other
// corners than its own.
TEST_P(LibraryOwnPanels, AreLeftAsTheThemeBuildsThem)
{
    ASSERT_TRUE(built_apart());
    auto design = shown();
    drawn(*design);
    const FrameReader look(frame_, theme().page);
    // Between two hints, over and under where their letters are.
    for (const float x : {1500.0f, 1650.0f, 1800.0f})
    {
        for (const float y : {kBarTop + 12.0f, kBarTop + kBarHeight - 13.0f})
            EXPECT_TRUE(alike(look.at(x, y), theme().surface)) << x << ", " << y;
    }
    // Its line at the right: a pen's is a pixel or two off.
    bool lined = false;
    const int reach = theme().style == hui::ui::SurfaceStyle::sketch ? 8 : 0; // half pixels
    for (int step = -2 - reach; step <= reach; ++step)
    {
        const float x = kBarRight + 0.5f * static_cast<float>(step);
        lined = lined || alike(look.at(x, kBarTop + kBarHeight * 0.5f), theme().outline);
    }
    EXPECT_TRUE(lined);
}

// The panel that counts down to closing ORION lay on the upper edge of the
// sort and view pickers, and in a theme with hard shadows further down on
// them.
TEST_P(LibraryPanels, ThePanelThatClosesOrionEndsAboveThePickers)
{
    hui::orion::LibraryPrefs quiet;
    quiet.check_updates = quiet.auto_art = false;
    auto design = shown(quiet);
    InputFrame held = press(Action::back);
    send(*design, held, 0.0f);
    held.pressed = 0;
    for (int frame = 0; frame < 30; ++frame)
        send(*design, held, 0.0f);
    ASSERT_TRUE(shows(*design, "Keep holding")) << screen(*design);
    int panels = 0;
    for (const Drawn &one : drawn(*design))
    {
        // What has an edge at the top right: a soft shadow has none.
        const float *r = one.shape.rect;
        const auto kind = static_cast<hui::gfx::Shape>(static_cast<int>(one.shape.params[3]));
        if (r[0] < 1200.0f || r[1] < 20.0f || r[1] > kPickersTop - 10.0f ||
            kind == hui::gfx::Shape::shadow || kind == hui::gfx::Shape::glyph)
            continue;
        panels += r[2] > 200.0f && r[3] > 50.0f ? 1 : 0;
        EXPECT_LE(r[1] + r[3], kPickersTop) << r[0] << ", " << r[1];
    }
    EXPECT_GE(panels, 1);
}

// The card over Settings that says what is under way is the theme's too: it
// was a round one with a soft shadow in all of them.
TEST_P(LibraryOwnPanels, TheActivityCardIsOneOfThem)
{
    hui::orion::LibraryPrefs quiet;
    quiet.check_updates = quiet.auto_art = false;
    auto design = shown(quiet);
    context_.rescan_requested = true; // the emulators are being looked for
    send(*design, press(Action::r3));
    send(*design, idle(), 1.5f);
    // As wide as it is at least: 520, and 48 from the screen's edge.
    const Rect card{1920.0f - 48.0f - 520.0f, 40.0f, 520.0f, 64.0f};
    drawn(*design);
    ASSERT_TRUE(shows(*design, "Looking for emulators")) << screen(*design);
    const FrameReader look(frame_, theme().page);
    EXPECT_TRUE(alike(look.at(card.x + 300.0f, card.y + 8.0f), theme().surface));
    bool lined = false;
    const int reach = theme().style == hui::ui::SurfaceStyle::sketch ? 8 : 0; // half pixels
    for (int step = -2 - reach; step <= reach; ++step)
        lined =
            lined || alike(look.at(card.x + card.w + 0.5f * static_cast<float>(step), card.cy()),
                           theme().outline);
    EXPECT_TRUE(lined);
}

// Bars that are a rim and nothing else can be seen on a light page as well
// as on a dark one.
TEST_P(LibraryPanels, ARimCanBeSeenOnEveryPage)
{
    wear("outline");
    auto design = shown();
    drawn(*design);
    const FrameReader look(frame_, theme().page);
    float most = 1.0f;
    for (int step = -8; step <= 8; ++step)
    {
        const float x = kBarRight - 0.7f + 0.5f * static_cast<float>(step);
        most = std::max(most, hui::testing::contrast_of(
                                  look.at(x, kBarTop + kBarHeight * 0.5f),
                                  look.at(kBarRight + 12.0f, kBarTop + kBarHeight * 0.5f)));
    }
    EXPECT_GE(most, 1.3f);
}

INSTANTIATE_TEST_SUITE_P(Themes, LibraryPanels,
                         ::testing::Values("orion", "acrylic", "admin", "ant", "blueprint",
                                           "brutal", "candy", "chakra", "classic", "clay", "code",
                                           "contrast", "crisp", "daisy", "fresh", "friendly",
                                           "gloss", "hazard", "humane", "layers", "light",
                                           "neutral", "paper", "pico", "pill", "pixel", "sketch",
                                           "soft", "standard", "tiles", "utility"),
                         [](const auto &info) { return std::string(info.param); });
INSTANTIATE_TEST_SUITE_P(Themes, LibraryOwnPanels,
                         ::testing::Values("brutal", "classic", "hazard", "pixel", "sketch"),
                         [](const auto &info) { return std::string(info.param); });

} // namespace
