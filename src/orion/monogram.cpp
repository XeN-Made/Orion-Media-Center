// ORION Media Center - The letters a cover wears while its title has no picture: see monogram.hpp.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/monogram.hpp"

#include "core/letters.hpp"
#include "library/game_names.hpp"
#include "ui/fonts.hpp"

#include <cstddef>
#include <cstdint>

namespace hui::orion
{

namespace
{

bool is_apostrophe(std::uint32_t c)
{
    return c == '\'' || c == '`' || c == 0xB4 || c == 0x2018 || c == 0x2019;
}

} // namespace

std::string monogram(std::string_view full_name, const gfx::Font &face)
{
    // Without the tags behind it: "Quiet Bay (Disc 2)" is no "QD".
    const std::string name = library::rom_display_name(std::string(full_name) + ".");
    std::string letters;
    int words = 0;
    bool within = false;
    for (std::size_t at = 0; at < name.size() && words < 2;)
    {
        const std::size_t start = at;
        const std::uint32_t c = next_codepoint(name, &at);
        if (!is_letter(c))
        {
            within = within && is_apostrophe(c);
            continue;
        }
        if (within)
            continue;
        within = true;
        const std::string capital = ui::upper(std::string_view(name).substr(start, at - start));
        std::size_t first = 0;
        if (!face.draws(next_codepoint(capital, &first)))
            continue;
        letters += capital;
        ++words;
    }
    return letters;
}

} // namespace hui::orion
