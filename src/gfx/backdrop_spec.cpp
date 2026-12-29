// ORION Media Center - The darkest and the lightest tone of each backdrop.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx/backdrop_spec.hpp"

#include <algorithm>
#include <cmath>

namespace hui::gfx
{

namespace
{

// `much` of a light on top of a colour, as the shader adds them.
Color lit(Color c, Color light, float much)
{
    const auto sum = [much](float a, float b) { return std::clamp(a + b * much, 0.0f, 1.0f); };
    return {sum(c.r, light.r), sum(c.g, light.g), sum(c.b, light.b), 1.0f};
}

Color dimmed(Color c, float left)
{
    return {c.r * left, c.g * left, c.b * left, 1.0f};
}

// The darkest and the lightest of the colours it has seen.
class Range
{
  public:
    void see(Color c)
    {
        const float light = 0.2126f * std::pow(c.r, 2.2f) + 0.7152f * std::pow(c.g, 2.2f) +
                            0.0722f * std::pow(c.b, 2.2f);
        const Color solid{c.r, c.g, c.b, 1.0f};
        if (light < least_)
        {
            least_ = light;
            tones_.dark = solid;
        }
        if (light > most_)
        {
            most_ = light;
            tones_.light = solid;
        }
    }
    BackdropTones tones() const
    {
        return tones_;
    }

  private:
    BackdropTones tones_;
    float least_ = 2.0f;
    float most_ = -1.0f;
};

} // namespace

// Each case says once more what its branch of the shader paints
// (gfx/backdrop.cpp), at the places where that is darkest and lightest.
BackdropTones backdrop_tones(const BackdropSpec &spec)
{
    const Color c0 = spec.colors[0];
    const Color c1 = spec.colors[1];
    const Color c2 = spec.colors[2];
    const Color c3 = spec.colors[3];
    Range range;
    switch (spec.mode)
    {
    case BackdropMode::gradient:
        for (const Color base : {c0, c1})
        {
            range.see(base);
            range.see(lit(base, c2, spec.params[2]));
        }
        break;
    case BackdropMode::aurora:
        for (const Color base : {c0, c1})
        {
            for (const float cloud : {0.0f, 0.62f})
            {
                for (const float second : {0.0f, 0.45f})
                {
                    const Color sky = mix(mix(base, c2, cloud), c3, second);
                    range.see(sky);
                    range.see(dimmed(sky, 0.65f)); // the corners
                }
            }
        }
        break;
    case BackdropMode::grid:
        // The sky down to the light over the horizon,
        range.see(c0);
        range.see(c1);
        range.see(lit(lit(c1, c3, 0.17f), c2, 0.45f));
        // the sun at its top, in its middle and where it sets,
        range.see(lit(c3, c3, 0.12f));
        range.see(lit(mix(c3, c2, 0.5f), c3, 0.22f));
        range.see(lit(lit(mix(c3, c2, 0.8f), c3, 0.17f), c2, 0.45f));
        // and the floor with its lines.
        range.see(dimmed(c0, 0.4f));
        range.see(lit(c2, c2, 0.05f));
        break;
    case BackdropMode::stars:
        // The stars themselves are specks: a word hides them.
        for (const Color base : {c0, c1})
        {
            for (const float nebula : {0.0f, 0.35f})
            {
                for (const float second : {0.0f, 0.25f})
                    range.see(lit(lit(base, c2, nebula), c3, second));
            }
        }
        break;
    case BackdropMode::waves:
        range.see(c0);
        for (Color under : {mix(c0, c1, 0.4f), c1})
        {
            // Below each ribbon's edge, a line of its own, there is more of
            // them all; and two of the lines may cross.
            const auto ribbon = [&](int i)
            { return mix(c2, c3, static_cast<float>(std::min(i, 4)) / 4.0f); };
            for (int i = 0; i < 5; ++i)
            {
                range.see(under);
                range.see(lit(lit(under, ribbon(i), 0.3f), ribbon(i + 1), 0.3f));
                under = mix(under, ribbon(i), 0.16f);
            }
            range.see(under);
        }
        break;
    case BackdropMode::bokeh:
        for (const Color base : {c0, c1})
        {
            range.see(base);
            range.see(lit(base, c2, 0.24f)); // two or three discs, one over the other
            range.see(lit(base, c3, 0.24f));
        }
        break;
    case BackdropMode::phosphor:
        range.see(lit(c0, c1, 0.19f)); // the corners
        range.see(lit(c0, c1, 1.0f));
        break;
    case BackdropMode::paper:
        range.see(c0);
        range.see(c1);
        range.see(lit(c0, c2, 0.5f));
        break;
    case BackdropMode::dots:
        for (const Color base : {c0, c1})
        {
            range.see(base);
            range.see(lit(base, c2, 0.35f));
        }
        break;
    case BackdropMode::vista:
        range.see(c0);
        range.see(c1);
        range.see({1.0f, 0.96f, 0.84f, 1.0f}); // the sun, and its light on the sky round it
        range.see(lit(mix(c0, c1, 0.35f), {1.0f, 0.9f, 0.7f, 1.0f}, 0.5f));
        for (const float depth : {0.0f, 1.0f / 3.0f, 2.0f / 3.0f, 1.0f})
            range.see(mix(mix(c2, c3, depth), c1, (1.0f - depth) * 0.55f));
        break;
    default:
        range.see({0.0f, 0.0f, 0.0f, 1.0f}); // nothing is painted: a black screen
        break;
    }
    return range.tones();
}

} // namespace hui::gfx
