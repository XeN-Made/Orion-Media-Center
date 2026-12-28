// ORION Media Center - NetBIOS' messages: a Windows PC by its name, and what a PC is called.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// A Windows PC (and a NAS that speaks NetBIOS) answers for its name on the
// local network, where DNS does not know it: a question to everyone on UDP
// port 137 (RFC 1002). This is the text of the questions and the reading of
// the answers; the sockets are the caller's (platform/ps5/smb.cpp).
//
//   send netbios_question(id, "MEDIA-PC", NetbiosAsk::file_server) to everyone
//   for each answer: address = netbios_address(id, answer, its sender)
//
//   send netbios_question(id, "*", NetbiosAsk::names) to one machine
//   name = netbios_machine_name(id, answer)

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace hui
{

constexpr int kNetbiosPort = 137;

// Who shares files under a name; who is in a workgroup; or, asked of one
// machine, all the names it has.
enum class NetbiosAsk
{
    file_server,
    workgroup,
    names,
};

std::string netbios_question(std::uint16_t id, std::string_view name, NetbiosAsk what);

// The address in an answer to question `id`, in the machine's own byte order;
// 0 where there is none. A PC gives one for each network it is on, Hyper-V's
// and WSL's too, which lead nowhere from outside: the one nearest `to` is
// taken (the answer's sender, or the console's own address).
std::uint32_t netbios_address(std::uint16_t id, std::string_view answer, std::uint32_t to);

// What the machine that answered question `id` is called; empty for none.
std::string netbios_machine_name(std::uint16_t id, std::string_view answer);

// How many leading bits two addresses share: a machine on several networks
// is reached at the one nearest the console's own.
int nearness(std::uint32_t a, std::uint32_t b);

} // namespace hui
