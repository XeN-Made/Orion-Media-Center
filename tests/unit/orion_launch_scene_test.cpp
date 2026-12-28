// ORION Media Center - Tests: the launch scene, in which a game's case opens and it goes in.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_scene.hpp"

#include "font_loader.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

namespace hui
{
namespace
{

constexpr std::uint32_t kCover = 70;
constexpr std::uint32_t kPrint = 71;
constexpr std::uint32_t kPicture = 72;
constexpr std::uint32_t kSheet = 73; // the machine's picture
constexpr std::uint32_t kLid = 74;   // and the one of its lid on its way

class OrionLaunchScene : public ::testing::Test
{
  protected:
    // A system's game: its case, what is in it, what plays it.
    static orion::LaunchGame game_of(const char *system)
    {
        orion::LaunchGame game;
        game.shape =
            *system == '\0' ? library::console_case_shape() : library::case_shape_of(system);
        game.medium.shape = library::medium_shape_of(system);
        game.medium.name = "Amber Vault";
        game.medium.mark = orion::medium_mark(system);
        game.machine = orion::machine_picture(orion::machine_of(system));
        return game;
    }
    // A game being started, its machine's pictures there from the start.
    static orion::LaunchScene started(const char *system)
    {
        orion::LaunchScene scene;
        scene.begin(game_of(system));
        scene.set_machine(kSheet, kLid);
        return scene;
    }
    void draw(const orion::LaunchScene &scene, const orion::LaunchScene::FrontPainter &front = {})
    {
        list_.clear();
        scene.draw(list_, fonts_, front);
    }
    static void run(orion::LaunchScene &scene, float seconds)
    {
        for (int i = 0; i < static_cast<int>(std::lround(seconds * 60.0f)); ++i)
            scene.update(1.0f / 60.0f);
    }
    // Which of the shapes shows the picture with this texture; -1 for none.
    // (A plain shape joins the run it is drawn in, whatever texture that has.)
    int shape_of(std::uint32_t texture) const
    {
        for (const gfx::Run &run : list_.runs())
        {
            for (std::uint32_t i = run.first; i < run.first + run.count && !run.mesh; ++i)
            {
                if (run.texture == texture && is_picture(list_.instances()[i]))
                    return static_cast<int>(i);
            }
        }
        return -1;
    }
    static gfx::Shape kind_of(const gfx::Instance &shape)
    {
        return static_cast<gfx::Shape>(static_cast<int>(shape.params[3]));
    }
    static bool is_picture(const gfx::Instance &shape)
    {
        return kind_of(shape) == gfx::Shape::image ||
               (kind_of(shape) == gfx::Shape::quad && shape.params[0] > 0.5f);
    }
    bool shows(std::uint32_t texture) const
    {
        return shape_of(texture) >= 0;
    }
    // Where it is, between its corners furthest apart; on a sheet, where on
    // that.
    gfx::Rect place_of(std::uint32_t texture) const
    {
        if (!shows(texture))
            return {};
        const gfx::Instance &shape = list_.instances()[static_cast<std::size_t>(shape_of(texture))];
        if (kind_of(shape) == gfx::Shape::image)
            return {shape.rect[0], shape.rect[1], shape.rect[2], shape.rect[3]};
        return {shape.rect[0], shape.rect[1], shape.border_color[0] - shape.rect[0],
                shape.border_color[1] - shape.rect[1]};
    }
    // How many shapes show it.
    int count_of(std::uint32_t texture) const
    {
        int count = 0;
        for (const gfx::Run &run : list_.runs())
        {
            for (std::uint32_t i = run.first; i < run.first + run.count && !run.mesh; ++i)
                count += run.texture == texture && is_picture(list_.instances()[i]) ? 1 : 0;
        }
        return count;
    }
    const gfx::Run *run_of(std::uint32_t texture) const
    {
        const int at = shape_of(texture);
        for (const gfx::Run &run : list_.runs())
        {
            if (at >= 0 && !run.mesh && static_cast<std::uint32_t>(at) >= run.first &&
                static_cast<std::uint32_t>(at) < run.first + run.count)
                return &run;
        }
        return nullptr;
    }
    // Where its corners are on the screen, whatever sheet it lies on.
    std::optional<std::array<gfx::Point, 4>> corners_of(std::uint32_t texture) const
    {
        const gfx::Run *run = run_of(texture);
        if (run == nullptr)
            return std::nullopt;
        const gfx::Rect r = place_of(texture);
        std::array<gfx::Point, 4> corners = {
            gfx::Point{r.x, r.y}, {r.x + r.w, r.y}, {r.x + r.w, r.y + r.h}, {r.x, r.y + r.h}};
        if (run->plane != 0)
        {
            for (gfx::Point &corner : corners)
                corner = list_.planes()[run->plane - 1].at(corner.x, corner.y);
        }
        return corners;
    }
    // How much of it is not cut off: 1 all of it, 0 none, or it is not drawn.
    float share_of(std::uint32_t texture) const
    {
        const gfx::Run *run = run_of(texture);
        if (run == nullptr)
            return 0.0f;
        const gfx::Rect r = place_of(texture);
        if (!run->cut)
            return 1.0f;
        const float w =
            std::min(r.x + r.w, run->inside.x + run->inside.w) - std::max(r.x, run->inside.x);
        const float h =
            std::min(r.y + r.h, run->inside.y + run->inside.h) - std::max(r.y, run->inside.y);
        return std::max(w, 0.0f) * std::max(h, 0.0f) / (r.w * r.h);
    }
    // Nothing to be seen of it but the edge it is taken out by: cut off, or
    // behind the machine's picture.
    bool hidden(std::uint32_t texture) const
    {
        if (share_of(texture) < 0.12f)
            return true;
        const auto machine = corners_of(kSheet);
        const gfx::Point at = middle_of(*corners_of(texture));
        return machine && shape_of(texture) < shape_of(kSheet) && at.x > (*machine)[0].x &&
               at.x < (*machine)[2].x && at.y > (*machine)[0].y && at.y < (*machine)[2].y;
    }
    static gfx::Point middle_of(const std::array<gfx::Point, 4> &corners)
    {
        gfx::Point sum;
        for (const gfx::Point &corner : corners)
            sum = {sum.x + corner.x * 0.25f, sum.y + corner.y * 0.25f};
        return sum;
    }
    // Which of the shapes shows this part of the machine's sheet, by where it
    // lies in it; -1 for none.
    int shape_of_layer(const orion::MachineLayer &layer, const orion::MachineSheet &sheet,
                       std::uint32_t texture) const
    {
        const float x = layer.from.x / static_cast<float>(sheet.width);
        const float y = layer.from.y / static_cast<float>(sheet.height);
        for (const gfx::Run &run : list_.runs())
        {
            for (std::uint32_t i = run.first; i < run.first + run.count && !run.mesh; ++i)
            {
                const float(&part)[4] = list_.instances()[i].extra;
                if (run.texture == texture && std::fabs(part[0] - x) < 1e-5f &&
                    std::fabs(part[1] - y) < 1e-5f)
                    return static_cast<int>(i);
            }
        }
        return -1;
    }
    bool shows_layer(const orion::MachineLayer &layer, const orion::MachineSheet &sheet,
                     std::uint32_t texture) const
    {
        return shape_of_layer(layer, sheet, texture) >= 0;
    }

    gfx::Font regular_ = testing::load_font("inter-regular");
    gfx::Font semibold_ = testing::load_font("inter-semibold");
    ui::Fonts fonts_{{&regular_, 10}, {&semibold_, 11}, {&semibold_, 11},
                     {&regular_, 10}, {&regular_, 10},  {&regular_, 10}};
    gfx::DrawList list_;
};

TEST_F(OrionLaunchScene, RunsItsLengthAndEnds)
{
    orion::LaunchScene scene;
    EXPECT_FALSE(scene.running());
    scene.update(1.0f); // nothing to move
    EXPECT_FLOAT_EQ(scene.age(), 0.0f);
    scene.begin({});
    EXPECT_TRUE(scene.running());
    // A stalled frame moves it on by a tenth of a second at most.
    scene.update(2.0f);
    EXPECT_LE(scene.age(), 0.1f + 1e-6f);
    int frames = 0;
    while (scene.running() && frames < 1000)
    {
        scene.update(1.0f / 60.0f);
        ++frames;
    }
    EXPECT_FALSE(scene.running());
    EXPECT_GE(scene.age(), scene.length());
    EXPECT_LT(scene.age(), scene.length() + 0.4f);
    // Begun again, it plays from its start.
    scene.begin({});
    EXPECT_FLOAT_EQ(scene.age(), 0.0f);
}

// Whether the helper that starts the game runs may be known only after the scene
// has played: it stays dark until ORION closes behind it. Where nothing came of
// the start it is played back in a moment, wherever it is.
TEST_F(OrionLaunchScene, StaysDarkWhileItIsHeldAndIsPlayedBack)
{
    orion::LaunchScene scene = started("Sony - PlayStation 2");
    scene.hold(true);
    run(scene, 30.0f);
    EXPECT_TRUE(scene.running());
    EXPECT_FLOAT_EQ(scene.age(), scene.length());
    draw(scene);
    const gfx::Instance &last = list_.instances().back();
    EXPECT_FLOAT_EQ(last.rect[2], gfx::kVirtualWidth);
    EXPECT_FLOAT_EQ(last.color_top[3], 1.0f); // nothing is seen through it
    scene.give_up();
    EXPECT_FALSE(scene.looking());
    run(scene, 0.4f);
    EXPECT_TRUE(scene.running());
    draw(scene);
    EXPECT_TRUE(shows(kSheet)); // its machine is on the screen again
    run(scene, 0.5f);
    EXPECT_FALSE(scene.running());
    // Early in it.
    scene = started("Sony - PlayStation 2");
    scene.hold(true);
    run(scene, 0.4f);
    scene.give_up();
    run(scene, 0.15f);
    EXPECT_FALSE(scene.running());
    // The next one ends by itself.
    scene.begin(game_of("Sony - PlayStation 2"));
    run(scene, scene.length() + 0.4f);
    EXPECT_FALSE(scene.running());
    // Neither is for a case that is looked into, or one that is not there.
    scene.hold(true);
    scene.give_up();
    EXPECT_FALSE(scene.running());
    scene.open(game_of("Sony - PlayStation 2"));
    scene.hold(true);
    scene.give_up();
    run(scene, 2.0f);
    EXPECT_TRUE(scene.looking());
    scene.close();
    run(scene, 1.0f);
    EXPECT_FALSE(scene.running());
    // The next start ends by itself again, as one does that is let go.
    scene.begin(game_of("Sony - PlayStation 2"));
    run(scene, scene.length() + 0.4f);
    EXPECT_FALSE(scene.running());
    scene = started("Sony - PlayStation 2");
    scene.hold(true);
    run(scene, 10.0f);
    scene.hold(false);
    run(scene, 0.4f);
    EXPECT_FALSE(scene.running());
}

// A lid or a tray has to shut over the game before it starts: a little longer
// than a cartridge takes, and no launch waits longer than that.
TEST_F(OrionLaunchScene, IsNoLongerThanItsMachineNeeds)
{
    const auto length = [](const char *system)
    {
        orion::LaunchScene scene;
        scene.begin(game_of(system));
        return scene.length();
    };
    const float cartridge = length("Nintendo - Nintendo 64");
    EXPECT_FLOAT_EQ(length(""), cartridge); // a slot
    EXPECT_FLOAT_EQ(length("Nintendo - Game Boy"), cartridge);
    for (const char *system :
         {"Sony - PlayStation", "Sony - PlayStation 2", "Nintendo - Nintendo Entertainment System"})
    {
        EXPECT_GT(length(system), cartridge) << system;
        EXPECT_LT(length(system), cartridge + 0.3f) << system;
    }
    EXPECT_LT(cartridge, 3.0f);
}

// A case opened to look inside stays open until it is closed, then shuts
// and ends; with nothing to move it is open and over at once.
TEST_F(OrionLaunchScene, OpensToBeLookedAtAndCloses)
{
    orion::LaunchScene scene;
    scene.close(); // nothing open
    EXPECT_FALSE(scene.running());
    scene.open({});
    EXPECT_TRUE(scene.looking());
    for (int i = 0; i < 600; ++i)
        scene.update(1.0f / 60.0f);
    EXPECT_TRUE(scene.running());
    EXPECT_TRUE(scene.looking());
    const float open_at = scene.age();
    EXPECT_GT(open_at, 0.5f);
    EXPECT_LT(open_at, 1.0f); // before anything lifts out of it
    draw(scene);
    EXPECT_FALSE(list_.empty());
    scene.close();
    EXPECT_FALSE(scene.looking());
    EXPECT_TRUE(scene.running());
    int frames = 0;
    while (scene.running() && frames < 600)
    {
        scene.update(1.0f / 60.0f);
        ++frames;
    }
    EXPECT_FALSE(scene.running());
    EXPECT_LT(frames, 60);
    // A launch after it is a launch: it runs to its end by itself.
    scene.begin({});
    EXPECT_FALSE(scene.looking());

    scene.open({}, true);
    EXPECT_FLOAT_EQ(scene.age(), open_at);
    scene.close();
    EXPECT_FALSE(scene.running());
}

// What a caller writes over the scene waits for this.
TEST_F(OrionLaunchScene, SaysHowFarThePageHasGoneIntoTheDark)
{
    orion::LaunchScene scene;
    EXPECT_FLOAT_EQ(scene.covered(), 0.0f);
    scene.open(game_of("Sony - PlayStation 2"));
    EXPECT_FLOAT_EQ(scene.covered(), 0.0f);
    float last = 0.0f;
    for (int frame = 0; frame < 24; ++frame)
    {
        draw(scene);
        ASSERT_FALSE(list_.instances().empty());
        EXPECT_NEAR(list_.instances()[0].color_top[3], 0.93f * scene.covered(), 0.001f) << frame;
        EXPECT_GE(scene.covered(), last);
        last = scene.covered();
        scene.update(1.0f / 60.0f);
    }
    EXPECT_FLOAT_EQ(last, 1.0f);
    scene.open(game_of("Sony - PlayStation 2"), true);
    EXPECT_FLOAT_EQ(scene.covered(), 1.0f) << "nothing moves: it is there at once";
    scene.close();
    EXPECT_FLOAT_EQ(scene.covered(), 0.0f);
}

// One that is turned round as it leaves the page throws a shadow as narrow as
// it looks: seen from its side, a bar as wide as its front lay under nothing.
TEST_F(OrionLaunchScene, ATurningCaseThrowsAShadowAsWideAsItLooks)
{
    for (const char *system : {"Sony - PlayStation 2", "Nintendo - Game Boy"})
    {
        SCOPED_TRACE(system);
        const orion::LaunchGame game = game_of(system);
        orion::LaunchScene scene;
        scene.begin(game);
        scene.come_from(orion::LaunchScene::Stand{
            {1400.0f, 380.0f, game.shape.width * 1.6f, game.shape.height * 1.6f}, 3.14159265f});
        float narrowest = 10000.0f;
        float strength = 0.0f;
        int frame = 0;
        for (; frame < 60; ++frame)
        {
            orion::LaunchScene::Stand at;
            list_.clear();
            scene.draw(
                list_, fonts_, [](const orion::CaseBox &, const gfx::Rect &, float) {},
                [&](const orion::LaunchScene::Stand &now, float) { at = now; });
            if (at.front.w <= 0.0f)
                break; // it opens
            const float px = at.front.w / game.shape.width;
            const float looks = at.front.w * std::fabs(std::cos(at.turn)) +
                                game.shape.depth * px * std::fabs(std::sin(at.turn));
            int shadows = 0;
            for (const gfx::Instance &one : list_.instances())
            {
                if (static_cast<gfx::Shape>(static_cast<int>(one.params[3])) !=
                        gfx::Shape::shadow ||
                    one.color_top[0] > 0.01f)
                    continue;
                const gfx::Rect dark{one.rect[0], one.rect[1], one.rect[2], one.rect[3]};
                if (std::fabs(dark.cx() - at.front.cx()) > at.front.w * 0.5f)
                    continue; // the machine's
                ++shadows;
                EXPECT_LE(dark.w, looks + 0.5f) << frame;
                EXPECT_GE(dark.w, looks * 0.9f) << frame;
                EXPECT_NEAR(dark.cx(), at.front.cx(), 0.5f) << frame;
                narrowest = std::min(narrowest, dark.w / at.front.w);
                // The page's own lies under it as it leaves: this one comes.
                if (frame == 0)
                    EXPECT_FLOAT_EQ(one.color_top[3], 0.0f);
                EXPECT_GE(one.color_top[3], strength) << frame;
                EXPECT_LT(one.color_top[3], strength + 0.12f) << frame;
                strength = one.color_top[3];
            }
            EXPECT_EQ(shadows, 1) << frame;
            scene.update(1.0f / 60.0f);
        }
        EXPECT_GT(frame, 12);
        EXPECT_LT(narrowest, 0.5f);
        EXPECT_GT(strength, 0.5f);
    }
}

// The case the page shows is the one that opens: it is there, solid, from the
// first moment, moves without a jump to where the case of a game started from
// anywhere else opens, turned to the eye by then, and back again.
TEST_F(OrionLaunchScene, TheCaseOfThePageIsTheOneThatOpens)
{
    using Stand = orion::LaunchScene::Stand;
    const auto between = [](const gfx::Rect &a, const gfx::Rect &b)
    {
        return std::max({std::fabs(a.x - b.x), std::fabs(a.y - b.y), std::fabs(a.w - b.w),
                         std::fabs(a.h - b.h)});
    };
    for (const char *system : {"Sony - PlayStation 2", "Nintendo - Game Boy"})
    {
        SCOPED_TRACE(system);
        const orion::LaunchGame game = game_of(system);
        const float mm = 1.6f;
        const Stand page{{1400.0f, 380.0f, game.shape.width * mm, game.shape.height * mm}, -0.5f};
        for (const bool look : {false, true})
        {
            SCOPED_TRACE(look);
            orion::LaunchScene scene;
            orion::LaunchScene alone; // from a page that shows no case
            for (orion::LaunchScene *one : {&scene, &alone})
            {
                if (look)
                    one->open(game);
                else
                    one->begin(game);
            }
            scene.come_from(page);
            // Where it is drawn: shut, with its sides, or by its front.
            struct Drawn
            {
                int shut = 0;
                int fronts = 0;
                Stand at;
                float on_page = 0.0f;
                float opacity = 1.0f;
            };
            const auto look_at = [&](const orion::LaunchScene &one)
            {
                Drawn drawn;
                const auto lay = [&]
                {
                    const std::size_t before = list_.instances().size();
                    list_.rounded_rect({0.0f, 0.0f, 4.0f, 4.0f}, 0.0f, gfx::Color::rgb(0xffffff));
                    drawn.opacity = list_.instances()[before].color_top[3];
                };
                list_.clear();
                one.draw(
                    list_, fonts_,
                    [&](const orion::CaseBox &, const gfx::Rect &front, float px)
                    {
                        ++drawn.fronts;
                        drawn.at.front = front;
                        EXPECT_NEAR(front.w, game.shape.width * px, 0.01f);
                        lay();
                    },
                    [&](const Stand &at, float on_page)
                    {
                        ++drawn.shut;
                        drawn.at = at;
                        drawn.on_page = on_page;
                        lay();
                    });
                return drawn;
            };
            const Drawn first = look_at(scene);
            EXPECT_EQ(first.shut, 1);
            EXPECT_EQ(first.fronts, 0);
            EXPECT_LT(between(first.at.front, page.front), 0.01f);
            EXPECT_FLOAT_EQ(first.at.turn, page.turn);
            EXPECT_FLOAT_EQ(first.on_page, 1.0f);
            EXPECT_FLOAT_EQ(first.opacity, 1.0f);
            // By its front alone, for a page that draws no sides: there at
            // once as well.
            float by_front = 0.0f;
            list_.clear();
            scene.draw(list_, fonts_,
                       [&](const orion::CaseBox &, const gfx::Rect &front, float)
                       {
                           const std::size_t before = list_.instances().size();
                           list_.rounded_rect(front, 0.0f, gfx::Color::rgb(0xffffff));
                           by_front = list_.instances()[before].color_top[3];
                       });
            EXPECT_FLOAT_EQ(by_front, 1.0f);
            const auto runs = [&](int frames)
            {
                Drawn last = look_at(scene);
                for (int i = 0; i < frames && scene.running(); ++i)
                {
                    scene.update(1.0f / 60.0f);
                    alone.update(1.0f / 60.0f);
                    const Drawn now = look_at(scene);
                    if (now.shut + now.fronts == 0)
                        break; // its lid has turned over, or it has gone
                    EXPECT_EQ(now.shut + now.fronts, 1) << scene.age();
                    // No jump, neither on its way nor as it opens.
                    EXPECT_LT(between(now.at.front, last.at.front), 100.0f) << scene.age();
                    if (now.fronts == 1 && last.shut == 1)
                    {
                        EXPECT_LT(between(now.at.front, last.at.front), 12.0f) << scene.age();
                        EXPECT_NEAR(last.at.turn, 0.0f, 0.02f);
                        EXPECT_NEAR(last.on_page, 0.0f, 0.02f);
                    }
                    if (scene.age() < 0.95f)
                        EXPECT_FLOAT_EQ(now.opacity, 1.0f) << scene.age();
                    if (now.fronts == 1)
                        EXPECT_LT(between(now.at.front, look_at(alone).at.front), 0.01f)
                            << scene.age();
                    last = now;
                }
                return last;
            };
            runs(200);
            if (!look)
                continue;
            // Shut again it goes back, to where the page has it by now.
            while (scene.age() < 0.8f)
                scene.update(1.0f / 60.0f);
            const Stand later{{1380.0f, 390.0f, page.front.w, page.front.h}, -0.4f};
            scene.come_from(later);
            scene.close();
            Drawn last;
            while (scene.running())
            {
                last = look_at(scene);
                scene.update(1.0f / 60.0f);
            }
            EXPECT_EQ(last.shut, 1);
            EXPECT_LT(between(last.at.front, later.front), 40.0f);
            // Or nowhere, if the page has none by then: it goes into the dark.
            scene.open(game);
            EXPECT_EQ(look_at(scene).shut, 0) << "the last one's";
            scene.come_from(page);
            run(scene, 1.0f);
            scene.come_from(std::nullopt);
            scene.close();
            while (scene.running())
            {
                last = look_at(scene);
                scene.update(1.0f / 60.0f);
            }
            EXPECT_EQ(last.shut, 0);
            EXPECT_LT(last.opacity, 0.4f);
        }
    }
}

TEST_F(OrionLaunchScene, DrawsEveryMomentOfEveryMachine)
{
    for (const orion::MachinePicture &machine : orion::machine_pictures())
    {
        SCOPED_TRACE(machine.key);
        // A disc's case for what takes a disc, a box for the rest.
        const bool laid =
            machine.port == orion::MachinePort::lid || machine.port == orion::MachinePort::tray;
        orion::LaunchGame game = game_of(laid ? "Sony - PlayStation 2" : "Nintendo - Game Boy");
        game.machine = &machine;
        orion::LaunchScene scene;
        draw(scene);
        EXPECT_TRUE(list_.empty());
        scene.begin(game);
        scene.set_machine(kSheet, machine.lid_sheet.width > 0 ? kLid : 0u);
        scene.set_cover(kCover, gfx::kFullUv, 0.8f);
        int painted = 0;
        while (scene.running())
        {
            draw(scene,
                 [&](const orion::CaseBox &box, const gfx::Rect &front, float px)
                 {
                     // The front is as large as the case is made.
                     EXPECT_NEAR(front.w, game.shape.width * px, 0.01f);
                     EXPECT_NEAR(front.h, game.shape.height * px, 0.01f);
                     const gfx::Point corners[4] = {box.at(front.x, front.y),
                                                    box.at(front.x + front.w, front.y),
                                                    box.at(front.x + front.w, front.y + front.h),
                                                    box.at(front.x, front.y + front.h)};
                     // Never asked for a front that shows its back.
                     EXPECT_TRUE(orion::facing(corners) || scene.age() > 0.4f);
                     ++painted;
                 });
            EXPECT_FALSE(list_.empty());
            for (const gfx::Instance &shape : list_.instances())
            {
                for (const float number : shape.rect)
                    ASSERT_TRUE(std::isfinite(number));
            }
            // Every sheet something is drawn on is one that can be seen.
            for (const gfx::Run &run : list_.runs())
            {
                for (int i = 0; i < 9 && run.plane != 0; ++i)
                    ASSERT_TRUE(std::isfinite(list_.planes()[run.plane - 1].map[i / 3][i % 3]));
            }
            scene.update(1.0f / 12.0f);
        }
        EXPECT_GT(painted, 2); // the caller's front, while the case is shut
        EXPECT_FALSE(shows(0u));
    }
}

// Where the photograph has its tray, its slot or its lid is where the game
// goes: at the end of its way it lies exactly there.
TEST_F(OrionLaunchScene, TheGameComesToWhereItsMachineTakesIt)
{
    for (const char *system :
         {"Sony - PlayStation", "Sony - PlayStation 2", "Nintendo - Nintendo 64",
          "Sega - Mega Drive - Genesis", "Sega - Dreamcast", "Atari - 2600"})
    {
        SCOPED_TRACE(system);
        orion::LaunchScene scene = started(system);
        const orion::MachinePicture &machine = *game_of(system).machine;
        scene.set_picture(kPicture, orion::medium_aspect(scene.medium()));
        std::optional<gfx::Point> before;
        float step = 0.0f; // the furthest it moves from one frame to the next
        for (; scene.age() < 2.03f; scene.update(1.0f / 60.0f))
        {
            draw(scene);
            const auto corners = corners_of(kPicture);
            if (!corners)
                continue;
            const gfx::Point now = middle_of(*corners);
            if (before)
                step = std::max(step, std::hypot(now.x - before->x, now.y - before->y));
            before = now;
        }
        ASSERT_TRUE(before.has_value());
        EXPECT_LT(step, 60.0f); // no jump on its way
        // Where the machine is on the screen now, by the picture of it.
        const int base = shape_of(kSheet);
        ASSERT_GE(base, 0);
        std::array<gfx::Point, 4> sheet = *corners_of(kSheet);
        const float scale = (sheet[1].x - sheet[0].x) / machine.base.to.w;
        const gfx::Point at{sheet[0].x - machine.base.to.x * scale,
                            sheet[0].y - machine.base.to.y * scale};
        const orion::MachineCamera camera(machine.view, scale, at);
        // (With a tray it is on its way in again already.) What stands there
        // has its face before its middle.
        const orion::Vec3 seat =
            machine.seat +
            machine.face * (machine.face.y < -0.5f ? scene.medium().shape.depth * 0.5f : 0.0f);
        const gfx::Point there = camera.see(seat);
        if (machine.port != orion::MachinePort::tray)
        {
            // (The mean of its corners is not quite its middle as it is seen.)
            EXPECT_NEAR(before->x, there.x, 6.0f);
            EXPECT_NEAR(before->y, there.y, 6.0f);
        }
        // Lit, the machine is on the screen, all of it.
        run(scene, 0.6f);
        draw(scene);
        sheet = *corners_of(kSheet);
        EXPECT_GT(sheet[0].x, -200.0f);
        EXPECT_LT(sheet[1].x, gfx::kVirtualWidth + 200.0f);
    }
}

// What has gone into a slot, into the back of a handheld or under a lid is
// seen no more; a cartridge in the top of its console stays in sight.
TEST_F(OrionLaunchScene, WhatIsInIsHiddenUnlessItStandsInTheTop)
{
    for (const char *system : {"", "Nintendo - Wii", "Sony - PlayStation 3", "Nintendo - Game Boy",
                               "Nintendo - Game Boy Advance", "Commodore - Amiga",
                               "Sony - PlayStation", "Sony - PlayStation 2", "Sega - Saturn"})
    {
        SCOPED_TRACE(system);
        orion::LaunchScene scene = started(system);
        scene.set_picture(kPicture, orion::medium_aspect(scene.medium()));
        run(scene, 1.4f);
        draw(scene);
        EXPECT_FLOAT_EQ(share_of(kPicture), 1.0f);
        run(scene, 1.2f);
        draw(scene);
        ASSERT_TRUE(scene.running());
        EXPECT_TRUE(hidden(kPicture));
        EXPECT_TRUE(shows(kSheet));
    }
    for (const char *system : {"Nintendo - Nintendo 64", "Sega - Mega Drive - Genesis",
                               "Nintendo - Super Nintendo Entertainment System"})
    {
        SCOPED_TRACE(system);
        orion::LaunchScene scene = started(system);
        scene.set_picture(kPicture, orion::medium_aspect(scene.medium()));
        run(scene, 2.6f);
        draw(scene);
        EXPECT_FALSE(hidden(kPicture));
        EXPECT_GT(share_of(kPicture), 0.5f);
        EXPECT_LT(share_of(kPicture), 0.95f);
    }
}

// Its lid stands open as the disc comes, and shuts over it; its tray comes
// out and goes in again.
TEST_F(OrionLaunchScene, ALidOpensAndShutsOverTheDisc)
{
    for (const char *system : {"Sony - PlayStation", "Nintendo - GameCube", "Sony - PlayStation 2",
                               "Nintendo - Nintendo Entertainment System"})
    {
        SCOPED_TRACE(system);
        orion::LaunchScene scene = started(system);
        const orion::MachinePicture &machine = *game_of(system).machine;
        bool moved = false;
        int shut = 0;
        int open = 0;
        for (; scene.age() < scene.length() - 0.05f; scene.update(1.0f / 60.0f))
        {
            draw(scene);
            moved = moved || shows(kLid);
            const bool is_shut = shows_layer(machine.shut, machine.sheet, kSheet);
            const bool is_open = shows_layer(machine.open, machine.sheet, kSheet);
            EXPECT_FALSE(is_shut && is_open) << scene.age();
            if (scene.age() > 0.3f && scene.age() < 0.6f)
                EXPECT_TRUE(is_shut) << scene.age();
            if (scene.age() > 1.15f && scene.age() < 1.85f)
                EXPECT_TRUE(is_open) << scene.age();
            if (scene.age() > 2.35f)
                EXPECT_TRUE(is_shut) << scene.age();
            shut += is_shut ? 1 : 0;
            open += is_open ? 1 : 0;
        }
        EXPECT_GT(shut, 20);
        EXPECT_GT(open, 40);
        // A lid passes through its own picture, a tray is pulled out.
        EXPECT_EQ(moved, machine.port != orion::MachinePort::tray);
        // Without that picture it opens at once: nothing is missing.
        scene.begin(game_of(system));
        for (; scene.age() < 2.0f; scene.update(1.0f / 30.0f))
        {
            scene.set_machine(kSheet, 0u);
            draw(scene);
            EXPECT_FALSE(shows(kLid));
        }
    }
}

// An open lid stands behind the disc that is laid under it; on its way down
// it comes before that disc.
TEST_F(OrionLaunchScene, AnOpenLidStandsBehindTheDiscAndShutsBeforeIt)
{
    for (const char *system : {"Sony - PlayStation", "Nintendo - GameCube", "Sega - Dreamcast"})
    {
        SCOPED_TRACE(system);
        orion::LaunchScene scene = started(system);
        const orion::MachinePicture &machine = *game_of(system).machine;
        scene.set_picture(kPicture, 1.0f);
        int laid = 0;
        int shut = 0;
        for (; scene.running(); scene.update(1.0f / 60.0f))
        {
            draw(scene);
            const int disc = shape_of(kPicture);
            if (scene.age() < 1.2f || disc < 0)
                continue;
            if (const int open = shape_of_layer(machine.open, machine.sheet, kSheet);
                open >= 0 && scene.age() < 1.85f)
            {
                EXPECT_LT(open, disc) << scene.age();
                ++laid;
            }
            if (const int lid = shape_of(kLid); lid >= 0)
            {
                EXPECT_GT(lid, disc) << scene.age();
                ++shut;
            }
        }
        EXPECT_GT(laid, 20);
        EXPECT_GT(shut, 5);
        // The picture of the moving lid can be let go before the machine's:
        // nothing is drawn of it then.
        scene.begin(game_of(system));
        run(scene, 0.85f);
        scene.set_machine(kSheet, kLid);
        draw(scene);
        ASSERT_TRUE(shows(kLid));
        scene.set_machine(kSheet, 0u);
        draw(scene);
        EXPECT_FALSE(shows(kLid));
        EXPECT_TRUE(shows(kSheet));
    }
}

// On a handheld the game comes on: its cover on the screen, its name on a
// second one. A console has no screen of its own.
TEST_F(OrionLaunchScene, AHandheldsScreenShowsTheGame)
{
    const auto lit = [this](const char *system, std::uint32_t cover)
    {
        orion::LaunchScene scene = started(system);
        scene.set_cover(cover, gfx::kFullUv, 1.0f);
        run(scene, 2.6f);
        list_.keep_text(true);
        draw(scene);
        list_.keep_text(false);
        return std::pair(count_of(kCover), list_.kept_text());
    };
    for (const char *system : {"Nintendo - Game Boy", "Nintendo - Game Boy Advance",
                               "Sony - PlayStation Portable", "Nintendo - Switch"})
    {
        SCOPED_TRACE(system);
        EXPECT_GE(lit(system, kCover).first, 1);
        // Without a cover it says which game it is.
        const auto [covers, said] = lit(system, 0u);
        EXPECT_EQ(covers, 0);
        EXPECT_TRUE(std::any_of(said.begin(), said.end(),
                                [](const std::string &text) { return text.starts_with("Amber"); }));
    }
    {
        const auto [covers, said] = lit("Nintendo - Nintendo DS", kCover);
        EXPECT_GE(covers, 1);
        EXPECT_FALSE(said.empty()); // on the lower one
    }
    EXPECT_EQ(lit("", kCover).first, 0);
    EXPECT_EQ(lit("Sony - PlayStation 2", kCover).first, 0);
}

// A machine's picture that is not there when the game sets off is not waited
// for, and does not turn up behind its back: the game comes to the middle by
// itself. One that comes in time fades in.
TEST_F(OrionLaunchScene, AMachineThatComesTooLateIsNotWaitedFor)
{
    orion::LaunchScene late;
    late.begin(game_of("Sony - PlayStation 2"));
    late.set_picture(kPicture, 1.0f);
    for (; late.running(); late.update(1.0f / 60.0f))
    {
        late.set_machine(late.age() > 1.0f ? kSheet : 0u, 0u);
        draw(late);
        EXPECT_FALSE(shows(kSheet)) << late.age();
        EXPECT_FALSE(shows(0u)) << late.age();
        if (late.age() < 1.7f || late.age() > 2.4f)
            continue;
        ASSERT_TRUE(shows(kPicture)) << late.age();
        EXPECT_NEAR(middle_of(*corners_of(kPicture)).x, gfx::kVirtualWidth * 0.5f, 1.0f);
        EXPECT_NEAR(middle_of(*corners_of(kPicture)).y, gfx::kVirtualHeight * 0.5f, 1.0f);
    }

    orion::LaunchScene in_time;
    in_time.begin(game_of("Sony - PlayStation 2"));
    run(in_time, 0.6f);
    in_time.set_machine(kSheet, 0u);
    draw(in_time);
    const auto brightness = [this]
    {
        const int at = shape_of(kSheet);
        return at < 0 ? 0.0f : list_.instances()[static_cast<std::size_t>(at)].color_top[0];
    };
    const float at_first = brightness();
    run(in_time, 0.1f);
    in_time.set_machine(kSheet, 0u);
    draw(in_time);
    const float then = brightness();
    run(in_time, 0.5f);
    draw(in_time);
    EXPECT_LT(at_first, 0.1f);
    EXPECT_GT(then, 0.2f);
    EXPECT_LT(then, 0.8f);
    EXPECT_GT(brightness(), 0.95f);
    // Let go while it plays, nothing is drawn of it, and the game goes on.
    in_time.set_machine(0u, 0u);
    draw(in_time);
    EXPECT_FALSE(shows(0u));
    EXPECT_FALSE(shows(kSheet));
    in_time.update(1.0f / 60.0f);
    EXPECT_TRUE(in_time.running());
}

// A machine comes out of the dark. Its picture with no light on it is black,
// and was a hole of its shape in a library that was still bright.
TEST_F(OrionLaunchScene, AMachineIsNoHoleInWhatItComesOver)
{
    struct Seen
    {
        float solid = 0.0f; // the most solid of its layers
        float light = 0.0f; // and what light is on that
    };
    const auto machine = [this]
    {
        Seen seen;
        for (const gfx::Run &run : list_.runs())
        {
            for (std::uint32_t i = run.first; i < run.first + run.count && !run.mesh; ++i)
            {
                const gfx::Instance &shape = list_.instances()[i];
                if (run.texture == kSheet && is_picture(shape) && shape.color_top[3] > seen.solid)
                    seen = {shape.color_top[3], shape.color_top[0]};
            }
        }
        return seen;
    };
    // A lid, a slot, a tray, a flap and a keyboard; there from the start, or
    // coming from the drive as the scene runs.
    for (const char *system :
         {"Sony - PlayStation", "Nintendo - Super Nintendo Entertainment System",
          "Sony - PlayStation 2", "Nintendo - Nintendo Entertainment System", "Commodore - 64"})
    {
        for (const float comes : {0.0f, 0.2f, 0.27f, 0.5f, 0.8f})
        {
            SCOPED_TRACE(std::string(system) + " at " + std::to_string(comes));
            orion::LaunchScene scene;
            scene.begin(game_of(system));
            scene.set_picture(kPicture, 1.0f);
            orion::LaunchScene at_once = started(system);
            at_once.set_picture(kPicture, 1.0f);
            for (; scene.age() < 1.2f; scene.update(1.0f / 60.0f), at_once.update(1.0f / 60.0f))
            {
                if (scene.age() >= comes)
                    scene.set_machine(kSheet, kLid);
                // What is on its way to it is as solid and as light as ever.
                const auto game = [&](const orion::LaunchScene &one)
                {
                    draw(one);
                    const int at = shape_of(kPicture);
                    if (at < 0)
                        return gfx::Color::rgb(0x000000, 0.0f);
                    const float(&c)[4] = list_.instances()[static_cast<std::size_t>(at)].color_top;
                    return gfx::Color{c[0], c[1], c[2], c[3]};
                };
                if (scene.age() > 0.85f)
                {
                    const gfx::Color now = game(scene);
                    const gfx::Color then = game(at_once);
                    EXPECT_FLOAT_EQ(now.a, then.a) << scene.age();
                    EXPECT_FLOAT_EQ(now.r, then.r) << scene.age();
                }
                draw(scene);
                const float page = 1.0f - list_.instances()[0].color_top[3]; // through the dark
                const Seen seen = machine();
                EXPECT_LT(page * seen.solid * (1.0f - seen.light), 0.06f) << scene.age();
            }
            EXPECT_FLOAT_EQ(machine().solid, 1.0f);
            EXPECT_GT(machine().light, 0.95f);
        }
    }
}

// What is in it is not the front of it a second time: open, a disc's case
// shows the disc, and its cover no more.
TEST_F(OrionLaunchScene, AnOpenCaseShowsWhatIsInItAndNotItsFront)
{
    for (const char *system : {"", "Sony - PlayStation", "Nintendo - Wii", "Sega - Saturn"})
    {
        SCOPED_TRACE(system);
        orion::LaunchScene scene;
        scene.open(game_of(system));
        scene.set_cover(kCover, gfx::kFullUv, 1.0f);
        run(scene, 0.25f);
        draw(scene);
        EXPECT_TRUE(shows(kCover)); // its front, shut
        run(scene, 1.0f);
        draw(scene);
        EXPECT_FALSE(shows(kCover));
        // A cartridge wears it on its label.
    }
    orion::LaunchScene scene;
    scene.open(game_of("Nintendo - Switch"));
    scene.set_cover(kCover, gfx::kFullUv, 1.0f);
    run(scene, 1.0f);
    draw(scene);
    EXPECT_TRUE(shows(kCover));
}

// A disc lies in the middle of its tray; what a cardboard box holds slides
// out at its right end and stands beside it.
TEST_F(OrionLaunchScene, ADiscLiesInItsTrayAndACartridgeStandsBesideItsBox)
{
    const auto open = [&](const char *system)
    {
        orion::LaunchScene scene;
        scene.open(game_of(system), true);
        scene.set_picture(kPicture, 1.0f);
        gfx::Rect front;
        draw(scene,
             [&](const orion::CaseBox &box, const gfx::Rect &at, float)
             {
                 front = at;
                 EXPECT_LT(box.sin_yaw, -0.3f); // its open end turned to the eye
             });
        return std::pair(front, place_of(kPicture));
    };
    {
        // The front of a wide-open case is not drawn: its inside is.
        const auto [front, disc] = open("Sony - PlayStation 2");
        EXPECT_FLOAT_EQ(front.w, 0.0f);
        EXPECT_GT(disc.w, 200.0f);
        EXPECT_NEAR(disc.w, disc.h, 1.0f);
        EXPECT_NEAR(disc.y + disc.h * 0.5f, 470.0f, 1.0f); // half way down the tray
        EXPECT_GT(disc.x, 700.0f);
        EXPECT_LT(disc.x + disc.w, 1500.0f);
    }
    for (const char *system : {"Nintendo - Nintendo 64", "Nintendo - Game Boy",
                               "Nintendo - Super Nintendo Entertainment System"})
    {
        SCOPED_TRACE(system);
        const auto [box, cartridge] = open(system);
        ASSERT_GT(box.w, 100.0f);
        ASSERT_GT(cartridge.w, 60.0f);
        EXPECT_GT(cartridge.x, box.x + box.w);
        EXPECT_LT(cartridge.x + cartridge.w, gfx::kVirtualWidth - 96.0f);
        // On the ground, as the box is.
        EXPECT_NEAR(cartridge.y + cartridge.h, box.y + box.h, 30.0f);
        // The two of them stand about the middle of the screen.
        EXPECT_NEAR((box.x + cartridge.x + cartridge.w) * 0.5f, gfx::kVirtualWidth * 0.5f, 60.0f);
    }
}

// A disc is all but as wide as the tall case of America's first PlayStation
// and Saturn games, and that has a hinge: the disc lies beside it, and the
// hollow it lies in stays inside the case.
TEST_F(OrionLaunchScene, ADiscLiesBesideTheHingeOfItsCase)
{
    struct Case
    {
        const char *system;
        float cover;
    };
    for (const Case &made : {Case{"Sega - Saturn", 0.6f}, Case{"Sega - Saturn", 0.65f},
                             Case{"Sega - Saturn", 1.0f}, Case{"Sony - PlayStation", 0.62f},
                             Case{"Sony - PlayStation", 1.0f}, Case{"Sega - Dreamcast", 1.0f},
                             Case{"Sony - PlayStation 2", 0.7f}, Case{"Nintendo - GameCube", 0.7f}})
    {
        SCOPED_TRACE(std::string(made.system) + ", " + std::to_string(made.cover));
        orion::LaunchGame game = game_of(made.system);
        game.shape = library::case_shape_of(made.system, made.cover);
        ASSERT_EQ(game.medium.shape.kind, library::MediumKind::disc);
        orion::LaunchScene scene;
        scene.open(game, true);
        scene.set_picture(kPicture, 1.0f);
        draw(scene);
        // The half of the case that stays: the first thing of its shape.
        gfx::Rect half;
        for (const gfx::Instance &shape : list_.instances())
        {
            if (static_cast<gfx::Shape>(static_cast<int>(shape.params[3])) ==
                    gfx::Shape::rounded_rect &&
                shape.rect[2] > 200.0f &&
                std::abs(shape.rect[2] / shape.rect[3] - game.shape.width / game.shape.height) <
                    0.001f)
            {
                half = {shape.rect[0], shape.rect[1], shape.rect[2], shape.rect[3]};
                break;
            }
        }
        ASSERT_GT(half.w, 0.0f);
        const float mm = half.w / game.shape.width;
        const gfx::Rect disc = place_of(kPicture);
        const float left = disc.x - half.x;
        const float right = half.x + half.w - disc.x - disc.w;
        const float hinge = game.shape.hinged ? game.shape.rim_spine : 4.0f;
        EXPECT_GT(left, (hinge + 2.0f) * mm);
        EXPECT_GT(right, (4.0f + 2.0f) * mm);
        // In the middle of what the hinge leaves, and as large as it is but
        // for a twentieth.
        EXPECT_NEAR(left - hinge * mm, right - 4.0f * mm, 1.0f);
        EXPECT_GT(disc.w, game.medium.shape.width * 0.94f * mm);
        EXPECT_LT(disc.w, game.medium.shape.width * 1.001f * mm);
    }
}

// A Switch card is no larger than a stamp beside its case: it is drawn large
// enough to be looked at, and its own picture in the shape that one has.
TEST_F(OrionLaunchScene, ACardIsLargeEnoughAndItsPictureKeepsItsShape)
{
    const orion::LaunchGame game = game_of("Nintendo - Switch");
    for (const float aspect : {21.0f / 31.0f, 0.55f, 1.3f})
    {
        SCOPED_TRACE(aspect);
        orion::LaunchScene scene;
        scene.open(game, true);
        scene.set_picture(kPicture, aspect);
        draw(scene);
        const gfx::Rect card = place_of(kPicture);
        // Its case is 500 pixels tall here.
        EXPECT_GT(std::max(card.w, card.h), 120.0f);
        EXPECT_LT(card.h, 300.0f);
        EXPECT_NEAR(card.w / card.h, aspect, 0.02f);
    }
}

// The cover on the lid is cut evenly to the sleeve, not stretched over it.
TEST_F(OrionLaunchScene, TheCoverIsCutToTheSleeve)
{
    const orion::LaunchGame game = game_of("Sony - PlayStation 2");
    const float sleeve = (game.shape.width - game.shape.rim_spine - game.shape.rim_open) /
                         (game.shape.height - 2.0f * game.shape.rim_ends);
    for (const float aspect : {0.5f, sleeve, 1.4f})
    {
        SCOPED_TRACE(aspect);
        orion::LaunchScene scene;
        scene.open(game);
        scene.set_cover(kCover, gfx::kFullUv, aspect);
        run(scene, 0.2f);
        draw(scene);
        ASSERT_TRUE(shows(kCover));
        const float(&part)[4] = list_.instances()[static_cast<std::size_t>(shape_of(kCover))].extra;
        const float wide = part[2] - part[0];
        const float tall = part[3] - part[1];
        EXPECT_NEAR(aspect * wide / tall, sleeve, 0.01f);
        EXPECT_NEAR(std::max(wide, tall), 1.0f, 0.001f);
        EXPECT_NEAR(part[0] + part[2], 1.0f, 0.001f); // as much on either side
        EXPECT_NEAR(part[1] + part[3], 1.0f, 0.001f);
    }
}

// Out of a box it comes from behind the front, then goes before it to its
// machine; and once it is in there, nothing of it is left.
TEST_F(OrionLaunchScene, ACartridgePassesBeforeItsBoxOnItsWay)
{
    orion::LaunchScene scene = started("Nintendo - Game Boy Advance");
    scene.set_picture(kPicture, 1.5f);
    int behind = 0;
    int before = 0;
    for (; scene.running(); scene.update(1.0f / 60.0f))
    {
        int front = -1; // the shapes there are when the box's front is drawn
        draw(scene, [&](const orion::CaseBox &, const gfx::Rect &, float)
             { front = static_cast<int>(list_.instances().size()); });
        const int cartridge = shape_of(kPicture);
        if (scene.age() > 2.05f)
            EXPECT_TRUE(hidden(kPicture)) << scene.age();
        if (front < 0 || cartridge < 0)
            continue;
        const bool lifted = scene.age() > 0.9f;
        EXPECT_EQ(cartridge >= front, lifted || scene.age() > 0.85f) << scene.age();
        ++(cartridge >= front ? before : behind);
    }
    EXPECT_GT(behind, 10);
    EXPECT_GT(before, 10);
}

// A case only looked into has no machine beside it to go to.
TEST_F(OrionLaunchScene, NoMachineStandsBesideACaseLookedInto)
{
    for (const char *system : {"", "Nintendo - Nintendo 64", "Nintendo - Switch"})
    {
        SCOPED_TRACE(system);
        orion::LaunchScene looked;
        looked.open(game_of(system));
        looked.set_machine(kSheet, kLid);
        run(looked, 2.0f);
        draw(looked);
        EXPECT_FALSE(shows(kSheet));
        orion::LaunchScene playing = started(system);
        while (playing.age() < looked.age())
            playing.update(1.0f / 240.0f);
        draw(playing);
        EXPECT_TRUE(shows(kSheet));
    }
}

// A picture is read as the case opens, and may come after it has: the drawn
// disc gives way to it, not from one frame to the next.
TEST_F(OrionLaunchScene, APictureThatComesLateFadesIn)
{
    for (const bool print : {false, true})
    {
        SCOPED_TRACE(print);
        const auto give = [print](orion::LaunchScene &scene, std::uint32_t texture)
        {
            if (print)
                scene.set_print(texture, 1.5f);
            else
                scene.set_picture(texture, 1.0f);
        };
        const auto in = [print](const orion::LaunchScene &scene)
        { return print ? scene.medium().print_in : scene.medium().picture_in; };
        const std::uint32_t texture = print ? kPrint : kPicture;
        orion::LaunchScene scene;
        scene.open(game_of(""));
        run(scene, 1.0f);
        give(scene, 0);
        run(scene, 1.0f);
        give(scene, texture);
        EXPECT_FLOAT_EQ(in(scene), 0.0f);
        draw(scene);
        EXPECT_FALSE(shows(texture));
        run(scene, 0.1f);
        give(scene, texture); // handed over on every frame
        EXPECT_GT(in(scene), 0.2f);
        EXPECT_LT(in(scene), 0.8f);
        draw(scene);
        EXPECT_TRUE(shows(texture));
        run(scene, 0.3f);
        EXPECT_FLOAT_EQ(in(scene), 1.0f);
        // Let go, the drawn one is there again.
        give(scene, 0);
        draw(scene);
        EXPECT_FALSE(shows(texture));

        // There before the case opened, or with nothing to move: at once.
        orion::LaunchScene early;
        early.begin(game_of(""));
        give(early, texture);
        EXPECT_FLOAT_EQ(in(early), 1.0f);
        orion::LaunchScene still;
        still.open(game_of(""), true);
        give(still, texture);
        EXPECT_FLOAT_EQ(in(still), 1.0f);
    }
}

// The next game's scene has nothing of the last one's.
// A picture of another edition lies in the case that is looked into, however it
// is shut again; into the machine goes what that takes, where it is seen.
TEST_F(OrionLaunchScene, OnlyWhatItsMachineTakesGoesIn)
{
    constexpr float kTape = 1.613f;
    orion::LaunchScene scene;
    scene.open(game_of("Commodore - 64"));
    EXPECT_TRUE(scene.takes(kTape, false));
    EXPECT_TRUE(scene.takes(1.0f, true));
    run(scene, 2.0f);
    scene.close();
    EXPECT_TRUE(scene.takes(kTape, false));
    scene.begin(game_of("Commodore - 64"));
    EXPECT_FALSE(scene.takes(kTape, false));
    EXPECT_FALSE(scene.takes(1.0f, true));
    EXPECT_TRUE(scene.takes(0.992f, false));
    // The back of an arcade machine is not seen: a disc goes in as well as
    // a cartridge.
    scene.begin(game_of("Sega - Naomi"));
    EXPECT_TRUE(scene.takes(1.0f, true));
    // Nor is there one to go into where no machine has a picture.
    orion::LaunchGame alone = game_of("Commodore - 64");
    alone.machine = nullptr;
    scene.begin(alone);
    EXPECT_TRUE(scene.takes(kTape, false));
    // A shop's card is no disc in a case either.
    scene.open(game_of("Sony - PlayStation"));
    EXPECT_FALSE(scene.takes(0.7f, false));
    EXPECT_TRUE(scene.takes(1.0f, true));
}

TEST_F(OrionLaunchScene, ASceneStartsWithItsOwnPictures)
{
    orion::LaunchScene scene;
    scene.open(game_of(""));
    scene.set_cover(kCover, gfx::kFullUv, 1.0f);
    scene.set_picture(kPicture, 1.0f);
    scene.set_print(kPrint, 1.0f);
    scene.open(game_of("Nintendo - Nintendo 64"));
    EXPECT_EQ(scene.medium().cover, 0u);
    EXPECT_EQ(scene.medium().picture, 0u);
    EXPECT_EQ(scene.medium().print, 0u);
}

} // namespace
} // namespace hui
