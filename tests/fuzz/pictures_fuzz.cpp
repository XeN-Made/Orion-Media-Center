// ORION Media Center - Fuzz program: decoding covers' pictures (PNG, JPEG, TGA, GIF, WebP).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/animation.hpp"
#include "library/icon.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

using namespace hui;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const std::string_view bytes(reinterpret_cast<const char *>(data), size);
    library::Image image;
    if (library::decode_png(bytes, library::kIconSize, &image))
        library::edge_colour(image);
    library::side_strip(image);
    library::picture_tones(image, library::kScreenShape);
    library::AnimationInfo info;
    if (library::probe_animation(bytes, &info))
    {
        library::AnimationPlan plan;
        if (library::plan_animation(info, &plan) == library::AnimationRefusal::none)
        {
            library::AnimationDecoder decoder;
            if (decoder.open(bytes, plan.factor))
            {
                int delay = 0;
                for (int frame = 0; frame < 24 && decoder.next(&image, &delay); ++frame)
                {
                }
            }
        }
    }
    return 0;
}
