// ORION Media Center - Letters: what a UTF-8 text is made of, and names as they are looked for.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hui
{

// The character at *index of a UTF-8 text, and *index moved on to the next
// one. Bytes that are none give U+FFFD.
std::uint32_t next_codepoint(std::string_view text, std::size_t *index);
// The other way: a character at the end of a UTF-8 text.
void append_codepoint(std::string *text, std::uint32_t c);

// Whether a character is a letter or a digit, of any script. Good enough for
// names: what is beyond ASCII is one, but for the signs of Latin-1, the
// general punctuation and symbols, those of East Asian text, and what is no
// text at all.
bool is_letter(std::uint32_t c);

// A name as ORION's own keyboard can type it: small letters without their
// accents ("Élan" is "elan", "Æther" is "aether"), the plain sign for a
// typographic one, and none for a trade mark's. That keyboard has no other
// letters, so a name with an accent could not be searched for, and by their
// bytes such names come after Z. Two names are the same, and one comes before
// another, by this. Other scripts stay as they are, Greek and Cyrillic in
// small letters; so do bytes that are no UTF-8.
std::string plain_name(std::string_view name);

// The order of names in a list: by that, and by their bytes where it is the
// same, so that there is one.
bool name_before(std::string_view a, std::string_view b);
void sort_names(std::vector<std::string> *names);

// The letter that one and an accent written after it are together: "e" and
// U+0301 are "é". File names that come from a Mac are written so. 0 where
// there is none that ORION's faces have.
std::uint32_t with_accent(std::uint32_t letter, std::uint32_t accent);

// What to draw for a character that no face at hand has, so that it does not
// become a question mark: what reads the same ("II" for Ⅱ, "Ş" for Ș, a
// blank for one that keeps two words together), and nothing for what takes no
// room. None for what has no such look: the letters of most scripts, pictures.
std::optional<std::string> look_alike(std::uint32_t c);

// Whether a name can be read where ORION shows it. Its faces have the letters
// of the Latin languages, of Greek and of Russian; a name in Japanese would be
// a row of question marks.
bool can_be_read(std::string_view name);
// Which of a game's names to show, given as they should be asked: the first
// that can be read, or else the first there is.
std::string name_to_show(const std::vector<std::string> &names);

} // namespace hui
