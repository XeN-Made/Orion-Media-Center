// ORION Media Center - Where the focus goes when a list is laid out again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The covers of a tab and the Continue playing row are laid out anew after
// whatever changes them: a star, a search, a title deleted, the library read
// again. The title in focus is looked for by its ID, since its place may be
// another one's by then:
//
//   - still in the list, it keeps the focus, wherever it is now;
//   - taken out of the list (deleted, hidden, moved, unstarred), it leaves
//     the focus to the one that came after it, which is where it was on the
//     screen, and at the end of the list to the one before;
//   - in another list (another tab, another search), the focus starts on the
//     first title.
//
//   const int focus = orion::focus_again(was, grid.focus(), now, same_tab);
//
// Sent to the first title every time, a player who deletes games far down a
// long tab comes all the way back for each of them, and the next Cross
// starts a game they did not choose.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace hui::orion
{

// The place in `now` of the title to focus. `was` is the list as it was laid
// out last and `focus` a place in it; both lists are the titles' IDs in their
// order. same_list: `now` is that list again, whatever joined or left it.
// 0 when nothing of it is left, as in an empty list.
int focus_again(const std::vector<std::string> &was, int focus,
                const std::vector<std::string_view> &now, bool same_list);

} // namespace hui::orion
