// ORION Media Center - Box art matching: a ROM's file name against the libretro thumbnail sets.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace hui::library
{

// The libretro thumbnail sets (thumbnails.libretro.com/<system>/Named_Boxarts/)
// name pictures after No-Intro releases: "Chrono Trigger (USA).png". ROMs on a
// console are often named otherwise ("3055 - Chrono Trigger (U)(XenoPhobia).nds"),
// so a match ignores tags, a scene release number, punctuation, "The" and
// "&", and then picks the release of the ROM's own region, else USA, World,
// Europe, Japan, else the one with the fewest tags.

// The pictures a thumbnail folder's index page links to, URL-decoded:
// "Chrono Trigger (USA).png".
std::vector<std::string> parse_art_index(std::string_view html);

// The same pictures in the repositories libretro's server is filled from
// (github.com/libretro-thumbnails), for when that server has them not: the
// address of a system's list, and of one picture of it.
std::string github_art_list(std::string_view system);
std::string github_art_url(std::string_view system, std::string_view picture);
// The pictures in such a list, GitHub's answer for a folder ("path" names
// each file in it). Read as text, not as a document: a big system's is
// megabytes long.
std::vector<std::string> parse_art_tree(std::string_view json);
// Some files there are links to another of the folder: then the "picture" is
// that one's name. The name, or empty when this is no link.
std::string art_link(std::string_view body);

// The picture for a ROM file among those, or empty.
std::string match_art(std::string_view rom_file, const std::vector<std::string> &pictures);

// The title alone, folded for comparison: "Legend of Zelda, The - The Minish
// Cap (USA)" and "The Legend of Zelda - The Minish Cap (U)" both give
// "legendofzeldatheminishcap". Letters lose their accents, those of other
// scripts stay (plain_name in core/letters.hpp). Empty for a name of signs
// alone, which tells no game from another.
std::string art_key(std::string_view name);

// Percent-encodes a path segment for a URL (everything but A-Z a-z 0-9 - _ . ~).
std::string url_encode(std::string_view text);

// GameTDB (art.gametdb.com) has covers the libretro sets lack (Switch) or
// that an emulator names its games by (PS5-ECAM's Wii U, 3DS and DS IDs).
// Its platform folder for a system ("wiiu", "3ds", "ds", "switch"), or empty.
std::string gametdb_platform(std::string_view system);
// The covers for a game's GameTDB ID, most likely first: the HQ cover, then
// the medium one, in the region the ID says (its fourth letter: E USA, P
// Europe, J Japan, K Korea), then USA, Europe and Japan.
std::vector<std::string> gametdb_covers(std::string_view platform, std::string_view id);
// Its folder for a system's full covers (back, spine and front side by side,
// what a case's sleeve is): the cover folders, and "wii" for GameCube and
// Wii discs. Empty when it has none.
std::string gametdb_full_platform(std::string_view system);
// A game's full covers, most likely first: HQ, then the normal size, in the
// regions gametdb_covers asks; then the same game as another region sold it
// (the ID's fourth letter: E in US, P in EN, J in JA), whose sleeve is
// better than a plain back.
std::vector<std::string> gametdb_full_covers(std::string_view platform, std::string_view id);
// Its folder for pictures of what a system's games come on: a disc as
// printed (round, its hole clear) or a cartridge, whole. Empty when it has
// none.
std::string gametdb_medium_platform(std::string_view system);
// A game's, most likely first: the larger one where the folder has it (Wii
// U), then the small one, in the regions gametdb_covers asks.
std::vector<std::string> gametdb_media(std::string_view platform, std::string_view id);
// GameTDB's Switch list (switchtdb.xml) as "<art_key of the title>\t<ID>\n"
// lines: Switch games are known by title ID, which the list does not have,
// so they are matched by name. The first ID of a title is kept.
std::string gametdb_title_index(std::string_view xml);
// The ID for a game's name in such an index, or empty.
std::string gametdb_id(std::string_view index, std::string_view name);

} // namespace hui::library
