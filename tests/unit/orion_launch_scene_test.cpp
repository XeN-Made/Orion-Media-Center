// ORION Media Center - Tests: the launch scene and what each system's games go into.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/launch_scene.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

TEST(OrionLaunchScene, SystemsHaveTheirMediumAndMachine)
{
    // A console title of the PS5's own: a disc into a console.
    EXPECT_EQ(orion::medium_of(""), orion::Medium::disc);
    EXPECT_EQ(orion::machine_of(""), orion::Machine::disc_console);
    EXPECT_EQ(orion::medium_of("Sony - PlayStation 2"), orion::Medium::disc);
    EXPECT_EQ(orion::machine_of("Microsoft - Xbox 360"), orion::Machine::disc_console);
    EXPECT_EQ(orion::medium_of("Sega - Mega-CD - Sega CD"), orion::Medium::disc);
    // Cartridges into a console's top.
    EXPECT_EQ(orion::medium_of("Nintendo - Nintendo 64"), orion::Medium::cartridge);
    EXPECT_EQ(orion::machine_of("Nintendo - Super Nintendo Entertainment System"),
              orion::Machine::cartridge_console);
    // Handhelds, whatever their games are on.
    EXPECT_EQ(orion::machine_of("Nintendo - Game Boy Advance"), orion::Machine::handheld);
    EXPECT_EQ(orion::medium_of("Nintendo - Game Boy Advance"), orion::Medium::cartridge);
    EXPECT_EQ(orion::machine_of("Nintendo - Nintendo DS"), orion::Machine::handheld);
    EXPECT_EQ(orion::machine_of("Sony - PlayStation Portable"), orion::Machine::handheld);
    EXPECT_EQ(orion::medium_of("Sony - PlayStation Portable"), orion::Medium::disc);
    EXPECT_EQ(orion::medium_of("Sony - PlayStation Vita"), orion::Medium::cartridge);
}

TEST(OrionLaunchScene, RunsItsLengthAndEnds)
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
    EXPECT_GE(scene.age(), orion::LaunchScene::kLength);
    // Begun again, it plays from its start.
    scene.begin({});
    EXPECT_FLOAT_EQ(scene.age(), 0.0f);
}

// A case opened to look inside stays open until it is closed, then shuts
// and ends; with nothing to move it is open and over at once.
TEST(OrionLaunchScene, OpensToBeLookedAtAndCloses)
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
    gfx::DrawList list;
    scene.draw(list);
    EXPECT_FALSE(list.empty());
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

TEST(OrionLaunchScene, DrawsEveryMomentOfEveryKind)
{
    for (const orion::Machine machine :
         {orion::Machine::disc_console, orion::Machine::cartridge_console,
          orion::Machine::handheld})
    {
        for (const orion::Medium medium : {orion::Medium::disc, orion::Medium::cartridge})
        {
            orion::LaunchGame game;
            game.machine = machine;
            game.medium = medium;
            orion::LaunchScene scene;
            gfx::DrawList idle;
            scene.draw(idle);
            EXPECT_TRUE(idle.empty());
            scene.begin(game);
            int painted = 0;
            while (scene.running())
            {
                gfx::DrawList list;
                scene.draw(list,
                           [&painted](gfx::DrawList &, const gfx::Rect &r)
                           {
                               EXPECT_GT(r.w, 0.0f);
                               EXPECT_GT(r.h, 0.0f);
                               ++painted;
                           });
                EXPECT_FALSE(list.empty());
                scene.update(1.0f / 30.0f);
            }
            // The caller's cartridge is asked for when there is a cartridge.
            EXPECT_EQ(painted > 0, medium == orion::Medium::cartridge);
        }
    }
}

} // namespace
} // namespace hui
