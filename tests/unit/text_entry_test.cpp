// ORION Media Center - Tests: what the library's keyboard types into.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/text_entry.hpp"

#include "orion/prefs.hpp"

#include <gtest/gtest.h>

#include <set>
#include <string>

namespace hui
{
namespace
{

using orion::Typing;

constexpr Typing kEvery[] = {
    Typing::none,         Typing::search,           Typing::new_tab,    Typing::new_tab_for_title,
    Typing::rename_tab,   Typing::rename_title,     Typing::theme_name, Typing::art_folder,
    Typing::rom_folder,   Typing::grid_key,         Typing::art_name,   Typing::romm_url,
    Typing::romm_code,    Typing::romm_search,      Typing::new_label,  Typing::new_label_for_title,
    Typing::rename_label, Typing::share_address,    Typing::share_user, Typing::share_password,
    Typing::console_user, Typing::console_password,
};

// Each thing typed is as long as what keeps it allows.
TEST(TextEntry, EachThingTypedHasItsLength)
{
    EXPECT_EQ(orion::typing_limit(Typing::search), 40u);
    // Names of tabs, labels and themes, as the settings file keeps them.
    for (const Typing typing : {Typing::new_tab, Typing::new_tab_for_title, Typing::rename_tab,
                                Typing::theme_name, Typing::new_label, Typing::new_label_for_title,
                                Typing::rename_label, Typing::romm_search, Typing::none})
        EXPECT_EQ(orion::typing_limit(typing), 24u) << static_cast<int>(typing);
    // A title's name is longer.
    EXPECT_EQ(orion::typing_limit(Typing::rename_title), orion::kMaxTitleName);
    EXPECT_EQ(orion::typing_limit(Typing::art_name), orion::kMaxTitleName);
    // Folders, addresses, keys and sign-ins.
    for (const Typing typing :
         {Typing::art_folder, Typing::rom_folder, Typing::grid_key, Typing::romm_url,
          Typing::romm_code, Typing::share_address, Typing::share_user, Typing::share_password,
          Typing::console_user, Typing::console_password})
        EXPECT_EQ(orion::typing_limit(typing), 160u) << static_cast<int>(typing);
}

// The empty field says what is wanted, differently for each thing but the
// ones that are the same thing asked from two places.
TEST(TextEntry, TheEmptyFieldSaysWhatIsWanted)
{
    std::set<std::string> hints;
    for (const Typing typing : kEvery)
    {
        const std::string hint = orion::typing_hint(typing);
        EXPECT_FALSE(hint.empty()) << static_cast<int>(typing);
        hints.insert(hint);
    }
    EXPECT_EQ(orion::typing_hint(Typing::search), "Search titles or IDs");
    // The keyboard closing shows the search's still.
    EXPECT_EQ(orion::typing_hint(Typing::none), orion::typing_hint(Typing::search));
    EXPECT_EQ(orion::typing_hint(Typing::new_tab), "Name the new tab");
    EXPECT_EQ(orion::typing_hint(Typing::new_tab_for_title), "Name the new tab");
    EXPECT_EQ(orion::typing_hint(Typing::new_label), "Name the new label");
    EXPECT_EQ(orion::typing_hint(Typing::new_label_for_title), "Name the new label");
    EXPECT_EQ(orion::typing_hint(Typing::rename_title), "A new name; empty gives it its own back");
    EXPECT_EQ(orion::typing_hint(Typing::share_address),
              "The share's address, like \\\\192.168.1.20\\games\\roms");
    EXPECT_EQ(orion::typing_hint(Typing::share_password), "Its password");
    EXPECT_EQ(orion::typing_hint(Typing::console_password), "A password Windows will ask for");
    // Twenty-two things typed, three pairs that share a hint.
    EXPECT_EQ(hints.size(), std::size(kEvery) - 3);
}

// Only the two passwords are secrets, and a secret never shows.
TEST(TextEntry, APasswordShowsAsAStarForEachCharacter)
{
    for (const Typing typing : kEvery)
        EXPECT_EQ(orion::typing_secret(typing),
                  typing == Typing::share_password || typing == Typing::console_password)
            << static_cast<int>(typing);
    EXPECT_EQ(orion::typing_shown(Typing::share_password, "hunter2"), "*******");
    EXPECT_EQ(orion::typing_shown(Typing::console_password, ""), "");
    // "pä€😀": four characters in ten bytes.
    EXPECT_EQ(
        orion::typing_shown(Typing::console_password, "p\xc3\xa4\xe2\x82\xac\xf0\x9f\x98\x80"),
        "****");
    // Anything else shows as typed.
    EXPECT_EQ(orion::typing_shown(Typing::share_user, "hunter2"), "hunter2");
    EXPECT_EQ(orion::typing_shown(Typing::search, "p\xc3\xa4"), "p\xc3\xa4");
}

// Blanks at the ends go: nobody sees them, and a key or an address with one
// does not work. A folder may be typed with a slash at its end. A password is
// what was typed.
TEST(TextEntry, WhatWasTypedIsKeptWithoutTheBlanksAtItsEnds)
{
    for (const Typing typing : kEvery)
    {
        const bool secret = orion::typing_secret(typing);
        EXPECT_EQ(orion::typing_result(typing, "  one two "), secret ? "  one two " : "one two")
            << static_cast<int>(typing);
        EXPECT_EQ(orion::typing_result(typing, "   "), secret ? "   " : "")
            << static_cast<int>(typing);
        const bool folder = typing == Typing::art_folder || typing == Typing::rom_folder;
        EXPECT_EQ(orion::typing_result(typing, "/data/art// "), secret   ? "/data/art// "
                                                                : folder ? "/data/art"
                                                                         : "/data/art//")
            << static_cast<int>(typing);
    }
    EXPECT_EQ(orion::typing_result(Typing::rom_folder, "/"), "/");
    EXPECT_EQ(orion::typing_result(Typing::search, ""), "");
}

// A folder or an address may be longer than its field: the end shows, where
// the typing goes on, from a whole character on.
TEST(TextEntry, ALongTextShowsItsEnd)
{
    const auto width = [](std::string_view text)
    { return static_cast<float>(text.size()) * 10.0f; };
    EXPECT_EQ(orion::typing_end("/mnt/usb0/roms", 140.0f, width), "/mnt/usb0/roms");
    EXPECT_EQ(orion::typing_end("/mnt/usb0/roms", 139.0f, width), "mnt/usb0/roms");
    EXPECT_EQ(orion::typing_end("/mnt/usb0/roms", 45.0f, width), "roms");
    // "€uro": the three bytes of its first character go together.
    EXPECT_EQ(orion::typing_end("\xe2\x82\xacuro", 55.0f, width), "uro");
    EXPECT_EQ(orion::typing_end("roms", 0.0f, width), "");
    EXPECT_EQ(orion::typing_end("", 0.0f, width), "");
}

// What a key types goes in whole or not at all.
TEST(TextEntry, TypesWholeCharactersUpToTheLimit)
{
    std::string text = "abc";
    EXPECT_TRUE(orion::type_text(&text, "d", 5));
    EXPECT_EQ(text, "abcd");
    // Two bytes where one is left: nothing is added, not half of it.
    EXPECT_FALSE(orion::type_text(&text, "\xc3\xa4", 5));
    EXPECT_EQ(text, "abcd");
    EXPECT_TRUE(orion::type_text(&text, "e", 5));
    EXPECT_FALSE(orion::type_text(&text, "f", 5));
    EXPECT_EQ(text, "abcde");
    // Exactly to the limit fits.
    std::string name;
    EXPECT_TRUE(
        orion::type_text(&name, std::string(24, 'x'), orion::typing_limit(Typing::new_tab)));
    EXPECT_FALSE(orion::type_text(&name, "y", orion::typing_limit(Typing::new_tab)));
    EXPECT_EQ(name.size(), 24u);
    EXPECT_TRUE(orion::type_text(&name, "", 24)); // nothing always fits
}

// Backspace takes one character, however many bytes it is.
TEST(TextEntry, ErasesOneWholeCharacter)
{
    std::string text = "p\xc3\xa4\xe2\x82\xac\xf0\x9f\x98\x80"; // p ä € 😀
    orion::erase_last(&text);
    EXPECT_EQ(text, "p\xc3\xa4\xe2\x82\xac");
    orion::erase_last(&text);
    EXPECT_EQ(text, "p\xc3\xa4");
    orion::erase_last(&text);
    EXPECT_EQ(text, "p");
    orion::erase_last(&text);
    EXPECT_EQ(text, "");
    orion::erase_last(&text); // nothing left: nothing happens
    EXPECT_EQ(text, "");
    // Stray continuation bytes with no lead go together.
    std::string broken = "\x80\x80";
    orion::erase_last(&broken);
    EXPECT_EQ(broken, "");
}

} // namespace
} // namespace hui
