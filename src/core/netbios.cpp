// ORION Media Center - NetBIOS' messages: a Windows PC by its name, and what a PC is called.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/netbios.hpp"

#include <algorithm>
#include <cstddef>

namespace hui
{

namespace
{

constexpr std::size_t kHeader = 12;
constexpr std::size_t kNameLength = 16; // 15 characters, and the kind of the name

unsigned byte_at(std::string_view bytes, std::size_t at)
{
    return static_cast<unsigned char>(bytes[at]);
}

// Where the data of an answer to `id` starts: past the header, the name that
// was asked for, its type, class and time to live, and the data's length. 0
// for what is no answer to it, and for one that says no.
std::size_t data_of(std::uint16_t id, std::string_view answer)
{
    if (answer.size() <= kHeader || (byte_at(answer, 0) << 8 | byte_at(answer, 1)) != id ||
        (byte_at(answer, 2) & 0x80) == 0 || (byte_at(answer, 3) & 0x0f) != 0)
        return 0;
    // The name written out, or two bytes that say where it was before.
    const std::size_t name = (byte_at(answer, kHeader) & 0xc0) == 0xc0 ? 2 : 2 * kNameLength + 2;
    const std::size_t data = kHeader + name + 10;
    return data <= answer.size() ? data : 0;
}

} // namespace

std::string netbios_question(std::uint16_t id, std::string_view name, NetbiosAsk what)
{
    const bool of_one = what == NetbiosAsk::names;
    std::string question(50, '\0');
    const auto put = [&question](std::size_t at, unsigned value)
    { question[at] = static_cast<char>(value); };
    put(0, id >> 8);
    put(1, id & 0xffu);
    // To everyone.
    put(2, of_one ? 0x00 : 0x01);
    put(3, of_one ? 0x00 : 0x10);
    put(5, 1); // one question
    // The name in capitals, filled up with blanks ("*" with zeros), then its
    // kind; each of the 16 bytes as two letters.
    put(kHeader, 2 * kNameLength);
    for (std::size_t i = 0; i < kNameLength; ++i)
    {
        unsigned c = of_one ? 0x00 : ' ';
        if (i == kNameLength - 1)
            c = what == NetbiosAsk::file_server ? 0x20 : 0x00;
        else if (i < name.size())
            c = byte_at(name, i);
        if (c >= 'a' && c <= 'z')
            c -= 'a' - 'A';
        put(kHeader + 1 + 2 * i, 'A' + (c >> 4));
        put(kHeader + 2 + 2 * i, 'A' + (c & 0x0f));
    }
    put(47, of_one ? 0x21 : 0x20);
    put(49, 0x01);
    return question;
}

std::uint32_t netbios_address(std::uint16_t id, std::string_view answer, std::uint32_t to)
{
    const std::size_t data = data_of(id, answer);
    if (data == 0)
        return 0;
    const std::size_t end = std::min<std::size_t>(
        answer.size(), data + (byte_at(answer, data - 2) << 8) + byte_at(answer, data - 1));
    std::uint32_t best = 0;
    for (std::size_t at = data; at + 6 <= end; at += 6) // two bytes of flags, then the address
    {
        std::uint32_t address = 0;
        for (std::size_t i = 2; i < 6; ++i)
            address = address << 8 | byte_at(answer, at + i);
        if (address != 0 && (best == 0 || nearness(address, to) > nearness(best, to)))
            best = address;
    }
    return best;
}

std::string netbios_machine_name(std::uint16_t id, std::string_view answer)
{
    constexpr std::size_t kEntry = kNameLength + 2; // a name and its flags
    const std::size_t data = data_of(id, answer);
    if (data == 0 || data == answer.size())
        return {};
    const std::size_t count = byte_at(answer, data);
    for (std::size_t i = 0; i < count && data + 1 + kEntry * (i + 1) <= answer.size(); ++i)
    {
        const std::string_view entry = answer.substr(data + 1 + kEntry * i, kEntry);
        // The machine's own is of kind 0, and no group's.
        if (byte_at(entry, kNameLength - 1) != 0 || (byte_at(entry, kNameLength) & 0x80) != 0)
            continue;
        std::string_view name = entry.substr(0, kNameLength - 1);
        while (!name.empty() && (name.back() == ' ' || name.back() == '\0'))
            name.remove_suffix(1);
        return std::string(name);
    }
    return {};
}

int nearness(std::uint32_t a, std::uint32_t b)
{
    int bits = 0;
    while (bits < 32 && ((a ^ b) & (0x80000000u >> bits)) == 0)
        ++bits;
    return bits;
}

} // namespace hui
