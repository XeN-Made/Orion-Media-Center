// ORION Media Center - Fuzz program: the RAR5 planner (game archives in several parts).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/rar5.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    if (size < 1)
        return 0;
    // The first byte says how the rest is cut into volumes (1 to 3).
    const std::size_t volumes = 1 + data[0] % 3;
    const std::string_view all(reinterpret_cast<const char *>(data) + 1, size - 1);
    const std::size_t each = all.size() / volumes;
    std::vector<hui::Rar5File> files;
    std::string why;
    hui::plan_rar5(
        volumes,
        [&](std::size_t volume, std::uint64_t offset, std::size_t count, std::string *out)
        {
            if (volume >= volumes)
                return false;
            const std::string_view part =
                all.substr(volume * each, volume + 1 == volumes ? std::string_view::npos : each);
            out->clear();
            if (offset < part.size())
                *out = std::string(part.substr(static_cast<std::size_t>(offset), count));
            return true;
        },
        &files, &why);
    return 0;
}
