#!/usr/bin/env bash
# ORION Media Center - Vendors stb_vorbis and stb_image (public domain / MIT) at pinned commits.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage: tools/update-stb.sh [commit] [vorbis|image|all]
#
# Each file is stored as .inc so the PS5 build, which compiles every .c under
# src/, only compiles it once, through src/third_party/stb/vorbis.c and
# image.c. UPSTREAM names the commit each of the two is from. They are
# updated apart: image.c reads GIFs with stb_image's own inner parts, so a
# new stb_image has to be checked against it; stb_vorbis is used as it is.

set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
commit=${1:-master}
which=${2:-all}
case $which in
    vorbis | image | all) ;;
    *)
        echo "usage: tools/update-stb.sh [commit] [vorbis|image|all]" >&2
        exit 2
        ;;
esac
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

git clone --quiet https://github.com/nothings/stb.git "$work/stb"
git -C "$work/stb" checkout --quiet "$commit"
resolved=$(git -C "$work/stb" rev-parse HEAD)

destination="$root/src/third_party/stb"
mkdir -p "$destination"

# vendor <upstream's file> <its name here>: copies it and records its commit.
vendor() {
    cp "$work/stb/$1" "$destination/$2"
    {
        [[ ! -f $destination/UPSTREAM ]] || awk -v file="$1" '$1 != file' "$destination/UPSTREAM"
        echo "$1 $resolved"
    } | sort > "$work/UPSTREAM"
    cp "$work/UPSTREAM" "$destination/UPSTREAM"
    echo "$1 vendored at $resolved"
}

[[ $which == image ]] || vendor stb_vorbis.c stb_vorbis.inc
[[ $which == vorbis ]] || vendor stb_image.h stb_image.inc
cp "$work/stb/LICENSE" "$destination/LICENSE"
