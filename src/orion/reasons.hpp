// ORION Media Center - Why something failed, in the language in use.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/i18n.hpp"

#include <string>
#include <string_view>

namespace hui::orion
{

// Why something failed, as the code that did it says it, in the language in
// use. It is said in English there ("could not write the file (disk full?)"):
// the logs are kept in it, and most of it comes off other threads, which do
// not know the language. ORION's own reasons are known here by their shape,
// what fills them (a path, a number) kept as it is; what a server or a
// library says and ORION has no words for stays as it came.
//
//   show_note(false, i18n::trf("Could not download {0}: {1}", {name, reason(error)}));
std::string reason(std::string_view english);
// The same in a language of the caller's own, for what another thread says
// (i18n::tr_in).
std::string reason_in(const i18n::Language *language, std::string_view english);
// The same for a network drive that did not open, with what to do about it
// where that is known (share_hint(), orion/shares.hpp).
std::string share_reason_in(const i18n::Language *language, std::string_view english);

} // namespace hui::orion
