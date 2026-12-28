// ORION Media Center - Whether a host is on the local network, where plain http is allowed.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace hui::net
{

// A server at home (a RomM server, a NAS) is often plain http on a private
// address; anything on the internet is asked over https only. Private:
// 10/8, 172.16/12, 192.168/16, 169.254/16, 127/8, and names with no dot or
// ending .local, .lan, .home or .internal.
inline bool is_local_host(std::string_view host)
{
    if (host.empty())
        return false;
    std::string name(host);
    for (char &c : name)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    int parts[4] = {-1, -1, -1, -1};
    int count = 0;
    int value = -1;
    bool numeric = true;
    for (const char c : name)
    {
        if (c >= '0' && c <= '9')
        {
            value = (value < 0 ? 0 : value) * 10 + (c - '0');
            if (value > 255)
            {
                numeric = false;
                value = 256; // a longer run of digits stays here: nothing to overflow
            }
        }
        else if (c == '.' && value >= 0 && count < 3)
        {
            parts[count++] = value;
            value = -1;
        }
        else
            numeric = false;
    }
    if (numeric && count == 3 && value >= 0)
    {
        parts[3] = value;
        return parts[0] == 10 || parts[0] == 127 || (parts[0] == 192 && parts[1] == 168) ||
               (parts[0] == 172 && parts[1] >= 16 && parts[1] <= 31) ||
               (parts[0] == 169 && parts[1] == 254);
    }
    if (name.find('.') == std::string::npos)
    {
        // "nas", "localhost": a name only the local network knows. A number
        // is no name: it is any address there is, "134744072" for 8.8.8.8.
        const bool hex = name.starts_with("0x");
        return name.find_first_not_of(hex ? "0123456789abcdef" : "0123456789", hex ? 2 : 0) !=
               std::string::npos;
    }
    for (const char *ending : {".local", ".lan", ".home", ".internal"})
    {
        const std::string_view tail(ending);
        if (name.size() > tail.size() &&
            name.compare(name.size() - tail.size(), tail.size(), tail) == 0)
            return true;
    }
    return false;
}

// The host of an http:// or https:// URL ("192.168.1.20" of
// "http://192.168.1.20:8080/api"), lowercased; empty for anything else.
inline std::string url_host(std::string_view url)
{
    std::size_t start = 0;
    if (url.rfind("http://", 0) == 0)
        start = 7;
    else if (url.rfind("https://", 0) == 0)
        start = 8;
    else
        return {};
    std::size_t end = url.find_first_of(":/?#", start);
    if (end == std::string_view::npos)
        end = url.size();
    std::string host(url.substr(start, end - start));
    for (char &c : host)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return host;
}

// Where a redirect leads. A plain http address on the internet is asked over
// https instead, which its server speaks as well as a rule (XboxUnity sends
// every cover's address as "http:/host/...", a slash short at that); one at
// home stays as it is, and so does one with a port of its own.
inline std::string redirect_target(std::string_view url)
{
    std::string to(url);
    for (const std::string_view scheme : {"https:", "http:"})
    {
        if (!to.starts_with(scheme))
            continue;
        const std::size_t host = to.find_first_not_of('/', scheme.size());
        if (host == std::string::npos)
            return to;
        to = std::string(scheme) + "//" + to.substr(host);
        break;
    }
    constexpr std::size_t kHost = 7; // past "http://"
    if (!to.starts_with("http://") || is_local_host(url_host(to)))
        return to;
    const std::size_t end = std::min(to.find_first_of("/?#", kHost), to.size());
    std::string host = to.substr(kHost, end - kHost);
    if (host.ends_with(":80"))
        host.resize(host.size() - 3);
    if (host.empty() || host.find(':') != std::string::npos)
        return to;
    return "https://" + host + to.substr(end);
}

} // namespace hui::net
