// ORION Media Center - What the launch helper says, handed to it in the language in use.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

namespace hui::orion
{

// The launch helper tells the player how a removal, an update or a start
// went while ORION is closed, through the system's notifications. It is a
// program of its own and knows no language but English, so ORION sends what
// its sentences read as in the language in use with every request: a line
// "@say <English>\t<translated>" for each that has a translation, none in
// English (payload/launcher/words.h).
//
//   load.request = request + orion::helper_words(); // orion/hand_over.hpp
std::string helper_words();

} // namespace hui::orion
