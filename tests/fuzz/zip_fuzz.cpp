// ORION Media Center - Fuzz program: the ZIP reader (updates, downloaded games).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/zip.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const std::string_view bytes(reinterpret_cast<const char *>(data), size);
    std::string error;
    std::size_t total = 0;
    hui::unzip(
        bytes,
        [&](const std::string &name, std::string_view file)
        {
            total += name.size() + file.size();
            // A byte of every page is read: what the reader hands over must
            // really be there, all of it.
            for (std::size_t i = 0; i < file.size(); i += 4096)
                total += static_cast<unsigned char>(file[i]);
            return true;
        },
        &error);
    return 0;
}
