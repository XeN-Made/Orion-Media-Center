// ORION Media Center - Tests: which machine plays a system's games, and its picture.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/machine_pictures.hpp"

#include "art_systems.hpp"
#include "core/save_file.hpp"
#include "library/game_machines.hpp"
#include "library/icon.hpp"
#include "library/medium_shapes.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace hui
{
namespace
{

using gfx::Point;
using gfx::Rect;
using orion::machine_of;
using orion::machine_picture;
using orion::machine_pictures;
using orion::MachineCamera;
using orion::MachineLayer;
using orion::MachinePicture;
using orion::MachinePort;
using orion::MachineSheet;
using orion::Pose;
using orion::Vec3;

const std::string kFolder = std::string(HUI_SOURCE_DIR) + "/assets/machines";

bool holds(const Rect &r, const Point &p)
{
    return p.x >= r.x && p.x <= r.x + r.w && p.y >= r.y && p.y <= r.y + r.h;
}

// How large a JPEG says it is.
MachineSheet size_of(const std::string &file)
{
    std::string bytes;
    if (!save::read_file(file, &bytes, 8u << 20))
        return {};
    const auto byte = [&](std::size_t at)
    { return static_cast<int>(static_cast<unsigned char>(bytes[at])); };
    for (std::size_t at = 2; at + 9 < bytes.size() && byte(at) == 0xff;)
    {
        const int kind = byte(at + 1);
        if (kind == 0xc0 || kind == 0xc2)
            return {byte(at + 7) * 256 + byte(at + 8), byte(at + 5) * 256 + byte(at + 6)};
        at += 2 + static_cast<std::size_t>(byte(at + 2) * 256 + byte(at + 3));
    }
    return {};
}

TEST(MachinePictures, EverySystemsGamesGoIntoAMachineThereIsAPictureOf)
{
    const std::vector<std::string> all = testing::art_systems();
    EXPECT_GT(all.size(), 100u);
    for (const std::string &system : all)
    {
        const std::string_view key = machine_of(system);
        EXPECT_NE(machine_picture(key), nullptr) << system << ": " << key;
    }
    EXPECT_EQ(machine_picture("no such machine"), nullptr);
    EXPECT_EQ(machine_picture(""), nullptr);
}

// What Console… offers has a machine of its own to go into, not one of its
// kind, and no two are the same.
TEST(MachinePictures, EveryConsoleOnOfferHasItsPicture)
{
    std::set<std::string_view> systems;
    for (const library::GameMachine &machine : library::game_machines())
    {
        EXPECT_TRUE(systems.insert(machine.system).second) << machine.system;
        EXPECT_NE(orion::machine_picture(orion::machine_of(machine.system)), nullptr)
            << machine.system;
        EXPECT_EQ(library::game_machine(machine.system), &machine);
    }
    EXPECT_EQ(library::game_machine(""), nullptr);
}

// "Nintendo - Wii" is how "Nintendo - Wii U" begins.
TEST(MachinePictures, SystemsWhoseNamesBeginAlikeHaveTheirOwnMachine)
{
    const std::pair<const char *, const char *> kinds[] = {
        {"", "ps5"},
        {"Sony - PlayStation", "ps1"},
        {"Sony - PlayStation 2", "ps2"},
        {"Sony - PlayStation 3", "ps3"},
        {"Sony - PlayStation Portable", "psp"},
        {"Sony - PlayStation Vita", "vita"},
        {"Nintendo - Wii", "wii"},
        {"Nintendo - Wii U", "wiiu"},
        {"Nintendo - Switch", "switch"},
        {"Nintendo - Switch 2", "switch2"},
        {"Nintendo - Game Boy", "gameboy"},
        {"Nintendo - Game Boy Color", "gbc"},
        {"Nintendo - Game Boy Advance", "gba"},
        {"Nintendo - Nintendo DS", "ds"},
        {"Nintendo - Nintendo DSi", "ds"},
        {"Nintendo - Nintendo 3DS", "n3ds"},
        {"Nintendo - Nintendo 64", "n64"},
        {"Nintendo - Nintendo 64DD", "n64"},
        {"Microsoft - Xbox", "xbox"},
        {"Microsoft - Xbox 360", "xbox360"},
        {"NEC - PC Engine - TurboGrafx 16", "turbografx"},
        {"NEC - PC Engine CD - TurboGrafx-CD", "pcduo"},
        {"NEC - PC Engine SuperGrafx", "pcengine"},
        {"SNK - Neo Geo", "neogeo"},
        {"SNK - Neo Geo CD", "neogeocd"},
        {"SNK - Neo Geo Pocket Color", "ngpc"},
        {"Commodore - 64", "c64"},
        {"Commodore - Amiga", "amiga"},
        {"Commodore - CD32", "cd32"},
        {"Atari - Jaguar", "jaguar"},
        {"FBNeo - Arcade Games", "arcade"},
        {"MAME", "arcade"},
    };
    for (const auto &[system, key] : kinds)
        EXPECT_EQ(machine_of(system), key) << system;
}

// Nobody can have a picture of every machine: the rest go into one of no
// make that takes what their games are on.
TEST(MachinePictures, ASystemWithoutAPictureHasAMachineOfItsKind)
{
    EXPECT_EQ(machine_of("DOS"), "pc");
    EXPECT_EQ(machine_of("ScummVM"), "pc");
    EXPECT_EQ(machine_of("Something - Else"), "anyconsole");
    EXPECT_EQ(machine_of("Mobile - J2ME"), "anyhandheld");
    // One of discs, by what is known of it.
    for (const std::string &system : testing::art_systems())
    {
        const std::string_view key = machine_of(system);
        if (key == "anydisc")
            EXPECT_EQ(library::medium_shape_of(system).kind, library::MediumKind::disc) << system;
        if (key == "anyconsole" || key == "anyhandheld")
            EXPECT_NE(library::medium_shape_of(system).kind, library::MediumKind::disc) << system;
    }
}

// The table is written together with the pictures: neither without the other.
TEST(MachinePictures, EveryPictureIsThereAndAsLargeAsTheTableSays)
{
    std::set<std::string> wanted;
    for (const MachinePicture &machine : machine_pictures())
    {
        SCOPED_TRACE(machine.key);
        const std::string name(machine.key);
        EXPECT_TRUE(wanted.insert(name + ".jpg").second) << "twice in the table";
        const MachineSheet sheet = size_of(kFolder + "/" + name + ".jpg");
        EXPECT_EQ(sheet.width, machine.sheet.width);
        // How solid it is, under its colours.
        EXPECT_EQ(sheet.height, 2 * machine.sheet.height);
        EXPECT_LE(sheet.height, library::kMachineSize);
        const std::string lid = kFolder + "/" + name + "-lid.jpg";
        if (machine.lid_sheet.width > 0)
        {
            wanted.insert(name + "-lid.jpg");
            const MachineSheet moving = size_of(lid);
            EXPECT_EQ(moving.width, machine.lid_sheet.width);
            EXPECT_EQ(moving.height, 2 * machine.lid_sheet.height);
            EXPECT_LE(moving.height, library::kMachineSize);
        }
        // Both are in the console's memory while the scene plays: no more
        // than three wallpapers' worth.
        const auto room = [](const MachineSheet &of)
        { return static_cast<long long>(of.width) * of.height * 4; };
        EXPECT_LE(room(machine.sheet) + room(machine.lid_sheet), 32ll << 20);
    }
    std::set<std::string> there;
    for (const auto &file : std::filesystem::directory_iterator(kFolder))
        there.insert(file.path().filename().string());
    EXPECT_EQ(there, wanted);
}

TEST(MachinePictures, EveryPartIsInsideItsPictureAndKeepsItsShape)
{
    for (const MachinePicture &machine : machine_pictures())
    {
        SCOPED_TRACE(machine.key);
        const auto inside = [](const MachineLayer &layer, const MachineSheet &sheet, float smaller)
        {
            EXPECT_GE(layer.from.x, 1.0f);
            EXPECT_GE(layer.from.y, 1.0f);
            EXPECT_LE(layer.from.x + layer.from.w, static_cast<float>(sheet.width) - 1.0f);
            EXPECT_LE(layer.from.y + layer.from.h, static_cast<float>(sheet.height) - 1.0f);
            EXPECT_NEAR(layer.to.w * smaller, layer.from.w, 1.0f);
            EXPECT_NEAR(layer.to.h * smaller, layer.from.h, 1.0f);
        };
        inside(machine.base, machine.sheet, 1.0f);
        for (const MachineLayer *layer : {&machine.shut, &machine.open, &machine.lit})
        {
            if (!layer->empty())
                inside(*layer, machine.sheet, 1.0f);
        }
        for (const MachineLayer &layer : machine.moves)
            inside(layer, machine.lid_sheet, 0.5f);
        // The machine itself is in its photograph, and all but fills it.
        EXPECT_GT(machine.rest.w, 400.0f);
        EXPECT_GT(machine.rest.h, 250.0f);
        EXPECT_GE(machine.rest.x + 2.0f, machine.base.to.x);
        EXPECT_LE(machine.rest.x + machine.rest.w, machine.base.to.x + machine.base.to.w + 2.0f);
        EXPECT_LE(machine.rest.y + machine.rest.h, machine.base.to.y + machine.base.to.h + 2.0f);
        // What opens has both its ends, and a lid what is in between.
        const bool lid = machine.port == MachinePort::lid || machine.port == MachinePort::flap;
        const bool opens = lid || machine.port == MachinePort::tray;
        EXPECT_EQ(!machine.shut.empty(), opens);
        EXPECT_EQ(!machine.open.empty(), opens);
        EXPECT_EQ(machine.moves.size() >= 8, lid);
        EXPECT_EQ(machine.lid_sheet.width > 0, lid);
        EXPECT_EQ(machine.shade > 0.0f, machine.port == MachinePort::lid);
        EXPECT_LT(machine.shade, 0.8f);
        if (machine.port == MachinePort::tray)
            EXPECT_GT(machine.out, 90.0f);
    }
}

TEST(MachinePictures, ItsScreensAreOnIt)
{
    int handhelds = 0;
    for (const MachinePicture &machine : machine_pictures())
    {
        SCOPED_TRACE(machine.key);
        ASSERT_LE(machine.screens, 2);
        handhelds += machine.port == MachinePort::behind && machine.screens > 0 ? 1 : 0;
        const MachineCamera camera(machine.view, 1.0f, {});
        for (int i = 0; i < machine.screens; ++i)
        {
            Point seen[4];
            for (int k = 0; k < 4; ++k)
            {
                seen[k] = camera.see(machine.screen[i][k]);
                EXPECT_GT(seen[k].x, machine.rest.x);
                EXPECT_LT(seen[k].x, machine.rest.x + machine.rest.w);
                EXPECT_GT(seen[k].y, machine.rest.y);
                EXPECT_LT(seen[k].y, machine.rest.y + machine.rest.h);
            }
            // Clockwise from its top left: a picture on it is not mirrored
            // and does not stand on its head.
            EXPECT_LT(seen[0].x, seen[1].x);
            EXPECT_LT(seen[3].x, seen[2].x);
            EXPECT_LT(seen[0].y, seen[3].y);
            EXPECT_LT(seen[1].y, seen[2].y);
        }
    }
    EXPECT_GE(handhelds, 10);
}

// The way in is as wide as what goes in, which comes to it from outside.
TEST(MachinePictures, EverySystemsGameFitsIntoItsMachine)
{
    for (const std::string &system : testing::art_systems())
    {
        const MachinePicture *machine = machine_picture(machine_of(system));
        ASSERT_NE(machine, nullptr);
        SCOPED_TRACE(system + " into " + std::string(machine->key));
        const library::MediumShape medium = library::medium_shape_of(system);
        for (const Vec3 &way : {machine->face, machine->top, machine->into})
            EXPECT_NEAR(dot(way, way), 1.0f, 0.01f);
        EXPECT_NEAR(dot(machine->face, machine->top), 0.0f, 0.01f);
        const MachineCamera camera(machine->view, 1.0f, {});
        const float along = std::fabs(dot(machine->into, machine->top));
        if (machine->port == MachinePort::lid || machine->port == MachinePort::tray)
        {
            // It is laid down: all of it on the machine, or on its tray.
            EXPECT_NEAR(std::fabs(dot(machine->face, {0.0f, 0.0f, 1.0f})), 1.0f, 0.35f);
            Pose pose{machine->seat, cross(machine->top, machine->face), machine->top};
            if (machine->port == MachinePort::tray)
                pose.middle = pose.middle - machine->into * machine->out;
            Point corners[4];
            camera.corners(pose, medium.width, medium.height, corners);
            const Rect &on = machine->port == MachinePort::tray ? machine->open.to : machine->rest;
            const Point middle = camera.see(pose.middle);
            EXPECT_TRUE(holds(on, middle));
            for (const Point &corner : corners)
            {
                // A disc has no corners: its edge is well inside them.
                EXPECT_TRUE(holds(on, {middle.x + (corner.x - middle.x) * 0.7f,
                                       middle.y + (corner.y - middle.y) * 0.7f}));
            }
            continue;
        }
        // It lies in the plane it moves in.
        EXPECT_NEAR(dot(machine->into, machine->face), 0.0f, 0.02f);
        if (!machine->has_edge)
            continue;
        const Vec3 edge = machine->edge[1] - machine->edge[0];
        const float room = std::sqrt(dot(edge, edge));
        const float across = along > 0.5f ? medium.width : medium.height;
        EXPECT_GE(room, across - 5.0f);
        // It is in: past the edge of its way in, half of it at least. (What
        // stands in the top of a machine is behind that edge as it is seen,
        // however little of it is under it.)
        const float deep = along > 0.5f ? medium.height : medium.width;
        const float past = dot(machine->seat - machine->edge[0], machine->into) + deep * 0.5f;
        if (machine->port != MachinePort::top)
            EXPECT_GT(past, deep * 0.45f);
    }
}

} // namespace
} // namespace hui
