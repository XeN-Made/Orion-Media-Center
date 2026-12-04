// ORION Media Center - The start screen: ORION's mark drawing itself while the library loads.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/start_screen.hpp"

#include "core/tween.hpp"

#include <algorithm>
#include <cmath>

namespace hui::orion
{

namespace
{

using gfx::Color;

constexpr float kPi = 3.14159265f;
// The mark, where the library's header has it small: a ring with a moon on
// it, the moon at this angle (clockwise from three o'clock).
constexpr float kCx = 960.0f;
constexpr float kCy = 410.0f;
constexpr float kRadius = 150.0f;
constexpr float kMoonAngle = 0.8f;
// The ring is drawn round in this long, starting at twelve o'clock; the
// moon rises onto it as the sweep ends, then the name comes up.
constexpr float kSweep = 0.9f;
constexpr float kMoonFrom = 0.6f;
constexpr float kMoonFor = 0.45f;
constexpr float kNameFrom = 0.8f;
constexpr float kNameFor = 0.5f;
constexpr float kSettled = kNameFrom + kNameFor;

const Color kAccent = Color::rgb(0x8fe3ff); // the ORION theme's
const Color kGold = Color::rgb(0xf2c45a);
const Color kBerry = Color::rgb(0xd7263d);
const Color kLeaves[3] = {Color::rgb(0x1f6b3f), Color::rgb(0x2e8b57), Color::rgb(0x3fa66a)};

// Days since 1970-01-01 to a month and day (Howard Hinnant's civil_from_days).
void month_day(std::int64_t days, int *month, int *day)
{
    days += 719468;
    const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const auto doe = static_cast<unsigned>(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    *day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    *month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
}

} // namespace

bool christmas_season(std::int64_t unix_seconds)
{
    if (unix_seconds <= 0)
        return false;
    int month = 0;
    int day = 0;
    month_day(unix_seconds / 86400, &month, &day);
    return month == 12 || (month == 1 && day <= 6);
}

StartScreen::StartScreen(bool christmas, bool reduced_motion)
    : christmas_(christmas), reduced_motion_(reduced_motion)
{
    if (christmas_)
        snow_.set_kind(Weather::Kind::snow);
    // Reduced motion: the mark is there whole from the start.
    if (reduced_motion_)
        age_ = kSettled;
}

void StartScreen::update(float dt)
{
    // Real time: a frame that came late moves the mark on by as long as it
    // took, so the sweep keeps its pace (a crawl reads as a fault). Only a
    // stall past a quarter second is cut short.
    age_ += std::clamp(dt, 0.0f, 0.25f);
    snow_.update(dt, reduced_motion_);
}

bool StartScreen::settled() const
{
    return age_ >= kSettled;
}

void StartScreen::draw(gfx::DrawList &list, const ui::Fonts &fonts, float opacity) const
{
    list.push_opacity(opacity);
    snow_.draw(list);

    const float drawn = tween::cubic_in_out(age_ / kSweep);
    list.glow({kCx - kRadius, kCy - kRadius, kRadius * 2.0f, kRadius * 2.0f}, kRadius,
              kRadius * 0.9f, (christmas_ ? kLeaves[2] : kAccent).with_alpha(0.28f * drawn));
    if (christmas_)
        draw_wreath(list, kCx, kCy, kRadius, drawn);
    else if (drawn > 0.0f)
    {
        list.arc(kCx, kCy, kRadius + kRadius * 0.085f, kRadius * 0.17f, 0.0f, drawn * 2.0f * kPi,
                 kAccent.with_alpha(0.9f));
        list.arc(kCx, kCy, kRadius - kRadius * 0.045f, kRadius * 0.03f, 0.0f, drawn * 2.0f * kPi,
                 Color::rgb(0xffffff, 0.45f));
    }

    // The moon rises onto the ring: it grows from a point, a little past
    // its size, and settles.
    const float rise = tween::clamp01((age_ - kMoonFrom) / kMoonFor);
    if (rise > 0.0f)
    {
        const float grow = rise < 0.7f ? tween::cubic_out(rise / 0.7f) * 1.08f
                                       : 1.08f - 0.08f * tween::smoothstep((rise - 0.7f) / 0.3f);
        const float mr = kRadius * 0.3f * grow;
        const float mx = kCx + std::cos(kMoonAngle) * kRadius;
        const float my = kCy + std::sin(kMoonAngle) * kRadius;
        list.glow({mx - mr, my - mr, mr * 2.0f, mr * 2.0f}, mr, mr * 1.2f,
                  Color::rgb(0xffffff, 0.55f * rise));
        list.circle(mx, my, mr, Color::rgb(0xffffff));
        if (christmas_)
            draw_hat(list, mx, my, mr);
    }

    // The name comes up from under its place as it fades in.
    const float name = tween::cubic_out((age_ - kNameFrom) / kNameFor);
    if (name > 0.0f)
    {
        const float lift = (1.0f - name) * 18.0f;
        ui::text(list, fonts.display, "ORION", kCx, 690.0f + lift, 104.0f,
                 Color::rgb(0xffffff, name), gfx::Align::center, 10.0f);
        ui::text(list, fonts.semibold, "MEDIA CENTER", kCx, 748.0f + lift, 28.0f,
                 kAccent.with_alpha(name), gfx::Align::center, 14.0f);
        if (christmas_)
            ui::text(list, fonts.semibold, "MERRY CHRISTMAS", kCx, 830.0f + lift, 30.0f,
                     kGold.with_alpha(name), gfx::Align::center, 9.0f);
    }

    // Working: three dots that brighten one after another; still with
    // reduced motion.
    const float dots = tween::clamp01((age_ - kNameFrom) / kNameFor);
    for (int i = 0; i < 3; ++i)
    {
        const float wave = reduced_motion_
                               ? 0.5f
                               : 0.5f + 0.5f * std::sin(age_ * 5.0f - static_cast<float>(i) * 0.9f);
        list.circle(kCx + static_cast<float>(i - 1) * 30.0f, 930.0f, 6.0f,
                    Color::rgb(0xffffff, dots * (0.25f + 0.6f * wave)));
    }
    list.pop_opacity();
}

// Evergreen round the ring: two rows of leaves, berries in threes, and a
// red bow at the bottom once the sweep has come round to it.
void StartScreen::draw_wreath(gfx::DrawList &list, float cx, float cy, float r, float drawn) const
{
    if (drawn <= 0.0f)
        return;
    // arc() measures from twelve o'clock; cos and sin from three.
    list.arc(cx, cy, r + r * 0.11f, r * 0.22f, 0.0f, drawn * 2.0f * kPi, kLeaves[0]);
    const float start = -kPi * 0.5f;
    constexpr int kLeafCount = 40;
    for (int i = 0; i < kLeafCount; ++i)
    {
        const float along = static_cast<float>(i) / kLeafCount;
        if (along > drawn)
            break;
        const float angle = start + along * 2.0f * kPi;
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        for (int row = 0; row < 2; ++row)
        {
            const float at = r + (row == 0 ? -r * 0.06f : r * 0.07f);
            const float wobble = (i % 3 == 0 ? 0.012f : -0.008f) * r;
            list.circle(cx + c * (at + wobble), cy + s * (at + wobble), r * 0.075f,
                        kLeaves[(i + row) % 3]);
        }
        if (i % 5 == 2)
        {
            // A cluster of three: two side by side along the ring, one
            // outside them.
            constexpr float kAlong[3] = {-1.0f, 1.0f, 0.0f};
            constexpr float kOut[3] = {-0.5f, -0.5f, 0.9f};
            const float size = r * 0.042f;
            for (int b = 0; b < 3; ++b)
            {
                const float bx = cx + c * r - s * kAlong[b] * size + c * kOut[b] * size;
                const float by = cy + s * r + c * kAlong[b] * size + s * kOut[b] * size;
                list.circle(bx, by, size, kBerry);
                list.circle(bx - size * 0.35f, by - size * 0.35f, size * 0.3f,
                            Color::rgb(0xffffff, 0.6f));
            }
        }
    }
    // The bow, at six o'clock, when the sweep has passed it.
    const float bow = tween::cubic_out((drawn - 0.5f) / 0.2f);
    if (bow <= 0.0f)
        return;
    const float bx = cx;
    const float by = cy + r + r * 0.06f;
    const float w = r * 0.26f * bow;
    list.rotated_rect({bx - w * 0.75f, by + w * 0.2f, w * 0.32f, w * 0.8f}, w * 0.08f, 0.35f,
                      Color::rgb(0xa8182c));
    list.rotated_rect({bx + w * 0.43f, by + w * 0.2f, w * 0.32f, w * 0.8f}, w * 0.08f, -0.35f,
                      Color::rgb(0xa8182c));
    list.triangle({bx - w * 1.1f, by - w * 0.45f, w * 0.9f, w * 0.9f}, kBerry, 0.0f, -1.5708f);
    list.triangle({bx + w * 0.2f, by - w * 0.45f, w * 0.9f, w * 0.9f}, kBerry, 0.0f, 1.5708f);
    list.circle(bx, by, w * 0.22f, Color::rgb(0xe8344b));
}

// A red hat with a white brim and bobble, tipped to the right.
void StartScreen::draw_hat(gfx::DrawList &list, float mx, float my, float r) const
{
    constexpr float kTilt = 0.45f;
    const float brim_y = my - r * 0.62f;
    const float h = r * 1.5f;
    const float w = r * 1.7f;
    const float cy = brim_y - h * 0.42f;
    const float cx = mx + std::sin(kTilt) * h * 0.18f;
    list.triangle({cx - w * 0.5f, cy - h * 0.5f, w, h}, kBerry, 0.0f, kTilt);
    const float tip_x = cx + std::sin(kTilt) * h * 0.5f;
    const float tip_y = cy - std::cos(kTilt) * h * 0.5f;
    list.circle(tip_x, tip_y, r * 0.22f, Color::rgb(0xffffff));
    list.rotated_rect({mx - r * 1.0f, brim_y - r * 0.2f, r * 2.0f, r * 0.42f}, r * 0.2f, 0.08f,
                      Color::rgb(0xf4f4f4));
}

} // namespace hui::orion
