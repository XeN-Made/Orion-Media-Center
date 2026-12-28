// ORION Media Center - The parts of a file's name: the name itself, its stem, its extension.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cctype>
#include <string>
#include <string_view>

namespace hui::library
{

inline std::string lower(std::string_view text)
{
    std::string out(text);
    for (char &c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

inline std::string trim(std::string_view text)
{
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0)
        text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0)
        text.remove_suffix(1);
    return std::string(text);
}

// A file's own name, without the folders above it.
inline std::string_view file_of(std::string_view path)
{
    return path.substr(path.rfind('/') + 1);
}

// The folders above it, with the slash at their end; empty where it has none.
inline std::string_view folder_of(std::string_view path)
{
    return path.substr(0, path.rfind('/') + 1);
}

// "Quiet Bay" for "Quiet Bay.cue".
inline std::string_view stem_of(std::string_view file)
{
    const std::size_t dot = file.rfind('.');
    return dot == std::string_view::npos || dot == 0 ? file : file.substr(0, dot);
}

// "cue" for "/data/psx/Quiet Bay.CUE", in lower case.
inline std::string extension_of(std::string_view file)
{
    // Of the file's own name: a digital Xbox 360 game has no extension, and
    // a dot in the name of a folder above it ("Mr. Lantern") is not one.
    file = file_of(file);
    const std::size_t dot = file.rfind('.');
    return dot == std::string_view::npos || dot + 1 >= file.size() ? std::string()
                                                                   : lower(file.substr(dot + 1));
}

} // namespace hui::library
