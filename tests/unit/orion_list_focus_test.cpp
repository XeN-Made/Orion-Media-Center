// ORION Media Center - Tests: where the focus goes when a list is laid out again.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/list_focus.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

namespace
{

using hui::orion::focus_again;

using Was = std::vector<std::string>;
using Now = std::vector<std::string_view>;

// The title that has the focus once `now` is laid out in place of `was`,
// where `on` had it. Another list, unless it is the same.
std::string_view focused(const Was &was, std::string_view on, const Now &now, bool same_list)
{
    int place = 0;
    while (was[static_cast<std::size_t>(place)] != on)
        ++place;
    return now[static_cast<std::size_t>(focus_again(was, place, now, same_list))];
}

// In the list, a title keeps the focus wherever it is: in another order, with
// others before it, on another tab, in what a search leaves.
TEST(ListFocus, ATitleKeepsItWhereverItIsNow)
{
    const Was was = {"a", "b", "c", "d"};
    for (const bool same : {true, false})
    {
        EXPECT_EQ(focused(was, "c", {"a", "b", "c", "d"}, same), "c");
        EXPECT_EQ(focused(was, "c", {"d", "c", "b", "a"}, same), "c");
        EXPECT_EQ(focused(was, "c", {"new", "a", "newer", "c"}, same), "c");
        EXPECT_EQ(focused(was, "c", {"c"}, same), "c");
    }
}

// One that left gives it to the next one that is still there, also when
// several left together, and the list has another order by now.
TEST(ListFocus, TheNextTitleTakesThePlaceOfOneThatLeft)
{
    const Was was = {"a", "b", "c", "d", "e"};
    EXPECT_EQ(focused(was, "a", {"b", "c", "d", "e"}, true), "b");
    EXPECT_EQ(focused(was, "c", {"a", "b", "d", "e"}, true), "d");
    EXPECT_EQ(focused(was, "b", {"a", "e"}, true), "e");
    EXPECT_EQ(focused(was, "c", {"e", "d", "new", "b", "a"}, true), "d");
}

// At the end of the list there is no next one: the last that is left has it.
TEST(ListFocus, AtTheEndTheOneBeforeTakesIt)
{
    const Was was = {"a", "b", "c", "d", "e"};
    EXPECT_EQ(focused(was, "e", {"a", "b", "c", "d"}, true), "d");
    EXPECT_EQ(focused(was, "e", {"a", "b"}, true), "b");
    EXPECT_EQ(focused(was, "d", {"a", "b", "c"}, true), "c");
    EXPECT_EQ(focused(was, "c", {"a"}, true), "a");
}

// Another tab or another search has no title "after" the one that is not in
// it, and neither has a list of which nothing is left: the first one.
TEST(ListFocus, AnotherListStartsOnItsFirstTitle)
{
    const Was was = {"a", "b", "c", "d"};
    EXPECT_EQ(focused(was, "b", {"a", "c", "d"}, false), "a");
    EXPECT_EQ(focused(was, "b", {"x", "y"}, false), "x");
    EXPECT_EQ(focused(was, "b", {"x", "y"}, true), "x");
}

// Lists with nothing in them, and a place no title has.
TEST(ListFocus, NothingIsReadPastTheEndOfAList)
{
    EXPECT_EQ(focus_again({}, 0, {}, true), 0);
    EXPECT_EQ(focus_again({}, 0, {"a", "b"}, true), 0);
    EXPECT_EQ(focus_again({"a", "b"}, 1, {}, true), 0);
    EXPECT_EQ(focus_again({"a", "b"}, 2, {"a", "b"}, true), 0);
    EXPECT_EQ(focus_again({"a", "b"}, -1, {"a", "b"}, true), 0);
}

} // namespace
