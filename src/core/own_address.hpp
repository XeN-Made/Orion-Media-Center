// ORION Media Center - The address the console knows itself by.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace hui::net
{

// Where the console's own services answer (the ELF loader, its FTP server,
// ShadowMountPlus, the sharing helper) and ORION serves its installer a
// package: 127.0.0.1. A test program with several consoles on one PC gives
// each a loopback address of its own (orion/test_mode.hpp), so that none of
// them talks to another's.
std::uint32_t own_address(); // as sockaddr_in holds it
std::string own_address_text();

// The address from here on, set before anything asks for it. False, and
// nothing changes, for one that is not the loopback's (127.x.x.x): what goes
// there is for this machine alone.
bool set_own_address(std::string_view text);

// Where ORION answers the whole network (its page for a phone or a PC): on
// every address the console has, or on that one alone.
std::uint32_t open_address();

} // namespace hui::net
