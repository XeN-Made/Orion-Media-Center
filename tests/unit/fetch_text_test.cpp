// ORION Media Center - Tests: what is brought to the console, and from where, in words.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/fetch_text.hpp"

#include <gtest/gtest.h>

namespace hui
{
namespace
{

using orion::Fetch;

// The library lists a drive's game like one of RomM's: its address tells
// which it is.
TEST(FetchText, AGameComesFromWhereItIsListed)
{
    EXPECT_EQ(orion::fetch_of("smb://s1/gba/Amber Vault.gba"), Fetch::drive_game);
    EXPECT_EQ(orion::fetch_of("http://nas:8080/api/roms/7/content/Amber%20Vault.gba"),
              Fetch::romm_game);
    // Only as the scheme: a server may well have the word in a path.
    EXPECT_EQ(orion::fetch_of("http://nas:8080/smb://s1/gba"), Fetch::romm_game);
}

TEST(FetchText, SaysWhatComesFromWhereAndHowMuch)
{
    const std::string game = "Amber Vault";
    EXPECT_EQ(orion::fetching_text(Fetch::romm_game, game), "Downloading Amber Vault from RomM…");
    EXPECT_EQ(orion::fetching_text(Fetch::romm_game, game, "12 MB"),
              "Downloading Amber Vault from RomM  ·  12 MB");
    EXPECT_EQ(orion::fetching_text(Fetch::drive_game, game),
              "Copying Amber Vault from the network drive…");
    EXPECT_EQ(orion::fetching_text(Fetch::drive_game, game, "12 MB"),
              "Copying Amber Vault from the network drive  ·  12 MB");
    // A save is not the game, and is too small to count.
    EXPECT_EQ(orion::fetching_text(Fetch::romm_save, game),
              "Bringing Amber Vault's save from RomM…");
    EXPECT_EQ(orion::fetching_text(Fetch::romm_save, game, "0 MB"),
              "Bringing Amber Vault's save from RomM…");
    EXPECT_EQ(orion::fetching_text(Fetch::romm_state, game, "0 MB"),
              "Bringing Amber Vault's save state from RomM…");
}

TEST(FetchText, SaysThatItIsHereOrWhyNot)
{
    const std::string game = "Amber Vault";
    EXPECT_EQ(orion::fetched_text(Fetch::romm_game, game, ""), "Downloaded Amber Vault from RomM");
    EXPECT_EQ(orion::fetched_text(Fetch::romm_game, game, "HTTP 500"),
              "Could not download Amber Vault: HTTP 500");
    EXPECT_EQ(orion::fetched_text(Fetch::drive_game, game, ""),
              "Copied Amber Vault from the network drive");
    EXPECT_EQ(orion::fetched_text(Fetch::drive_game, game, "no answer"),
              "Could not copy Amber Vault: no answer");
    EXPECT_EQ(orion::fetched_text(Fetch::romm_save, game, ""),
              "Brought Amber Vault's save from RomM");
    EXPECT_EQ(orion::fetched_text(Fetch::romm_save, game, "HTTP 500"),
              "Could not bring Amber Vault's save from RomM: HTTP 500");
    EXPECT_EQ(orion::fetched_text(Fetch::romm_state, game, ""),
              "Brought Amber Vault's save state from RomM");
    EXPECT_EQ(orion::fetched_text(Fetch::romm_state, game, "HTTP 500"),
              "Could not bring Amber Vault's save state from RomM: HTTP 500");
}

// The games ticked on RomM's screen, at the end: the ones that came are
// counted, and when some did not the reasons are where Activity keeps them.
TEST(FetchText, SaysHowManyOfThePickedGamesAreHere)
{
    EXPECT_EQ(orion::picked_text(1, 0), "1 game downloaded from RomM");
    EXPECT_EQ(orion::picked_text(12, 0), "12 games downloaded from RomM");
    EXPECT_EQ(orion::picked_text(9, 1),
              "9 of 10 games downloaded from RomM: Activity (L3) shows what went wrong");
    EXPECT_EQ(orion::picked_text(0, 2),
              "0 of 2 games downloaded from RomM: Activity (L3) shows what went wrong");
    // One alone: why it did not come is what its own note says.
    EXPECT_EQ(orion::picked_text(0, 1), "");
}

} // namespace
} // namespace hui
