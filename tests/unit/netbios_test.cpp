// ORION Media Center - Tests of NetBIOS' messages: the questions, and answers of every kind.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/netbios.hpp"

#include <gtest/gtest.h>

#include <initializer_list>
#include <utility>
#include <vector>

namespace hui
{
namespace
{

constexpr std::uint16_t kId = 0x5157;

constexpr std::uint32_t address(unsigned a, unsigned b, unsigned c, unsigned d)
{
    return a << 24 | b << 16 | c << 8 | d;
}

std::string bytes(std::initializer_list<unsigned> values)
{
    std::string text;
    for (const unsigned value : values)
        text += static_cast<char>(value);
    return text;
}

// An answer to kId as a Windows PC writes it, with this data.
std::string answer(const std::string &data, bool name_by_pointer = false)
{
    std::string text = bytes({0x51, 0x57, 0x85, 0x00, 0, 0, 0, 1, 0, 0, 0, 0});
    text +=
        name_by_pointer ? bytes({0xc0, 0x0c}) : bytes({0x20}) + std::string(32, 'C') + bytes({0});
    text += bytes({0x00, 0x20, 0x00, 0x01, 0, 0, 0, 60}); // type, class, time to live
    text +=
        bytes({static_cast<unsigned>(data.size() >> 8), static_cast<unsigned>(data.size() & 0xff)});
    return text + data;
}

std::string addresses(std::initializer_list<std::uint32_t> list)
{
    std::string data;
    for (const std::uint32_t one : list)
        data += bytes({0x00, 0x00, one >> 24, (one >> 16) & 0xff, (one >> 8) & 0xff, one & 0xff});
    return data;
}

// A name as it stands in a machine's list of its names.
std::string named(std::string name, unsigned kind, bool group = false)
{
    name.resize(15, ' ');
    return name + bytes({kind, group ? 0x84u : 0x04u, 0x00});
}

} // namespace

TEST(Netbios, AsksForANameInCapitals)
{
    const std::string question = netbios_question(0x1234, "media-pc", NetbiosAsk::file_server);
    ASSERT_EQ(question.size(), 50u);
    // To everyone, one question.
    EXPECT_EQ(question.substr(0, 13),
              bytes({0x12, 0x34, 0x01, 0x10, 0, 1, 0, 0, 0, 0, 0, 0, 0x20}));
    // "MEDIA-PC" in half bytes, blanks, and 0x20 for a file server.
    EXPECT_EQ(question.substr(13, 32), "ENEFEEEJEBCNFAEDCACACACACACACACA");
    EXPECT_EQ(question.substr(45), bytes({0, 0, 0x20, 0, 1}));

    const std::string group = netbios_question(0x1234, "WORKGROUP", NetbiosAsk::workgroup);
    EXPECT_EQ(group.substr(13, 32), "FHEPFCELEHFCEPFFFACACACACACACAAA");
    // One name too long for it ends where there is no more room.
    EXPECT_EQ(netbios_question(1, "ABCDEFGHIJKLMNOPQRS", NetbiosAsk::file_server),
              netbios_question(1, "ABCDEFGHIJKLMNO", NetbiosAsk::file_server));

    const std::string status = netbios_question(0x5203, "*", NetbiosAsk::names);
    EXPECT_EQ(status.substr(0, 6), bytes({0x52, 0x03, 0, 0, 0, 1}));
    EXPECT_EQ(status.substr(13, 32), "CK" + std::string(30, 'A'));
    EXPECT_EQ(status.substr(45), bytes({0, 0, 0x21, 0, 1}));
}

TEST(Netbios, TakesTheAddressThatCanBeReached)
{
    const std::uint32_t lan = address(192, 168, 1, 20);
    const std::uint32_t hyper_v = address(172, 28, 16, 1);
    const std::uint32_t wsl = address(172, 20, 240, 1);
    const std::uint32_t console = address(192, 168, 1, 41);

    EXPECT_EQ(netbios_address(kId, answer(addresses({lan})), console), lan);
    // A PC with Hyper-V and WSL says theirs first; from outside they lead nowhere.
    EXPECT_EQ(netbios_address(kId, answer(addresses({hyper_v, wsl, lan})), console), lan);
    EXPECT_EQ(netbios_address(kId, answer(addresses({hyper_v, lan, wsl})), lan), lan)
        << "asked by its sender";
    // Of two as near as one another, the first.
    EXPECT_EQ(netbios_address(kId, answer(addresses({hyper_v, wsl})), console), hyper_v);
    // None is no address, not even where nothing else is as near to it.
    EXPECT_EQ(netbios_address(kId, answer(addresses({0, hyper_v})), address(10, 0, 0, 41)),
              hyper_v);
    EXPECT_EQ(netbios_address(kId, answer(addresses({hyper_v, 0})), address(10, 0, 0, 41)),
              hyper_v);
    // The name may be given by a pointer to where it stood.
    EXPECT_EQ(netbios_address(kId, answer(addresses({wsl, lan}), true), console), lan);
}

TEST(Netbios, TakesNoAddressFromWhatIsNoAnswer)
{
    const std::uint32_t lan = address(192, 168, 1, 20);
    const std::string good = answer(addresses({lan}));
    ASSERT_EQ(netbios_address(kId, good, lan), lan);
    EXPECT_EQ(netbios_address(kId + 1, good, lan), 0u) << "another question's";
    EXPECT_EQ(netbios_address(kId, netbios_question(kId, "MEDIA-PC", NetbiosAsk::file_server), lan),
              0u)
        << "the question itself comes back to who sent it to everyone";
    std::string question = good;
    question[2] = 0x05; // as an answer is laid out, but it does not say it is one
    EXPECT_EQ(netbios_address(kId, question, lan), 0u);
    std::string no = good;
    no[3] = 0x03; // there is no such name
    EXPECT_EQ(netbios_address(kId, no, lan), 0u);
    // Cut short anywhere, it is read no further than it goes.
    for (std::size_t size = 0; size < good.size(); ++size)
        EXPECT_EQ(netbios_address(kId, good.substr(0, size), lan), 0u) << size;
    // The length it says is all it has, whatever comes after.
    std::string longer = answer("") + addresses({lan});
    EXPECT_EQ(netbios_address(kId, longer, lan), 0u);
}

TEST(Netbios, KnowsAMachineByItsOwnName)
{
    const std::string names = bytes({4}) + named("HOMEGROUP", 0x00, true) + named("SOMEONE", 0x03) +
                              named("MEDIA-PC", 0x20) + named("MEDIA-PC", 0x00);
    EXPECT_EQ(netbios_machine_name(kId, answer(names)), "MEDIA-PC")
        << "not its workgroup's, and not a service's";
    EXPECT_EQ(netbios_machine_name(kId, answer(bytes({1}) + named("FIFTEEN-LETTERS", 0x00))),
              "FIFTEEN-LETTERS");
    EXPECT_EQ(netbios_machine_name(kId, answer(bytes({1}) + named("HOMEGROUP", 0x00, true))), "");
    EXPECT_EQ(netbios_machine_name(kId, answer(bytes({0}))), "");
    EXPECT_EQ(netbios_machine_name(kId, answer("")), "");
    EXPECT_EQ(netbios_machine_name(kId + 1, answer(names)), "");
    // Fewer names than it says: those there are, and none is half read.
    const std::string whole = answer(bytes({9}) + named("NAS", 0x00));
    EXPECT_EQ(netbios_machine_name(kId, whole), "NAS");
    for (std::size_t size = 0; size < whole.size(); ++size)
        EXPECT_EQ(netbios_machine_name(kId, whole.substr(0, size)), "") << size;
}

TEST(Netbios, NearnessIsTheBitsInCommon)
{
    EXPECT_EQ(nearness(address(192, 168, 1, 20), address(192, 168, 1, 20)), 32);
    EXPECT_EQ(nearness(address(192, 168, 1, 20), address(192, 168, 1, 21)), 31);
    EXPECT_EQ(nearness(address(192, 168, 1, 20), address(192, 168, 2, 20)), 22);
    EXPECT_EQ(nearness(address(10, 0, 0, 1), address(192, 168, 1, 20)), 0);
}

} // namespace hui
