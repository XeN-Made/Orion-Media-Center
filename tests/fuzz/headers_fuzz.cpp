// ORION Media Center - Fuzz program: binary headers (metadata, discs, packages, moving pictures).
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/zip.hpp"
#include "library/animation.hpp"
#include "library/emulators.hpp"
#include "library/library.hpp"
#include "orion/packages.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

using namespace hui;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size)
{
    const std::string_view bytes(reinterpret_cast<const char *>(data), size);
    library::Title title;
    library::read_param_sfo(bytes, &title);
    library::Disc disc;
    library::read_nintendo_disc(bytes, &disc);
    library::xex_title_id(bytes);
    std::string id;
    std::string name;
    library::stfs_package(bytes, &id, &name);
    orion::find_content_id(bytes);
    orion::PackageId package;
    orion::read_package(bytes, &package);
    orion::is_ps5_package(bytes);
    orion::read_ps5_header(bytes, &package);
    library::AnimationInfo info;
    if (library::probe_animation(bytes, &info))
    {
        library::AnimationPlan plan;
        library::plan_animation(info, &plan);
    }
    // The size the file is said to have comes from the input too: a head
    // may be all there is of a file far longer, or claim to be.
    unzip_first_head(bytes, size + (size > 0 ? data[0] * 997u : 0u));
    return 0;
}
