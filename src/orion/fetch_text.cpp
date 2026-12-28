// ORION Media Center - What is being brought to the console, and from where, in words.
// Copyright (C) 2026 BlackBearReloaded
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/fetch_text.hpp"

#include "core/i18n.hpp"
#include "orion/reasons.hpp"
#include "orion/shares.hpp"

namespace hui::orion
{

using i18n::trf;

Fetch fetch_of(const std::string &remote)
{
    return remote.rfind(kShareScheme, 0) == 0 ? Fetch::drive_game : Fetch::romm_game;
}

std::string fetching_text(Fetch what, const std::string &name, const std::string &so_far)
{
    switch (what)
    {
    case Fetch::drive_game:
        return so_far.empty() ? trf("Copying {0} from the network drive…", {name})
                              : trf("Copying {0} from the network drive  ·  {1}", {name, so_far});
    case Fetch::romm_save:
        return trf("Bringing {0}'s save from RomM…", {name});
    case Fetch::romm_state:
        return trf("Bringing {0}'s save state from RomM…", {name});
    case Fetch::romm_game:
        break;
    }
    return so_far.empty() ? trf("Downloading {0} from RomM…", {name})
                          : trf("Downloading {0} from RomM  ·  {1}", {name, so_far});
}

std::string fetched_text(Fetch what, const std::string &name, const std::string &error)
{
    const bool here = error.empty();
    switch (what)
    {
    case Fetch::drive_game:
        return here ? trf("Copied {0} from the network drive", {name})
                    : trf("Could not copy {0}: {1}", {name, reason(error)});
    case Fetch::romm_save:
        return here ? trf("Brought {0}'s save from RomM", {name})
                    : trf("Could not bring {0}'s save from RomM: {1}", {name, reason(error)});
    case Fetch::romm_state:
        return here ? trf("Brought {0}'s save state from RomM", {name})
                    : trf("Could not bring {0}'s save state from RomM: {1}", {name, reason(error)});
    case Fetch::romm_game:
        break;
    }
    return here ? trf("Downloaded {0} from RomM", {name})
                : trf("Could not download {0}: {1}", {name, reason(error)});
}

std::string picked_text(int here, int missing)
{
    if (missing == 0)
        return i18n::plural(here, "{0} game downloaded from RomM",
                            "{0} games downloaded from RomM");
    if (here + missing == 1)
        return {};
    return trf("{0} of {1} games downloaded from RomM: Activity (L3) shows what went wrong",
               {std::to_string(here), std::to_string(here + missing)});
}

} // namespace hui::orion
