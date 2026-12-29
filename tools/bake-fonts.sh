#!/usr/bin/env bash
# ORION Media Center - Rebuild the baked SDF fonts in assets/fonts.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Each line of the table is: source TTF, output name, pixel size, SDF range,
# atlas size and glyph set. ORION shows title names it did not write and
# speaks languages with accents, in whichever theme the player wears, so
# every face bakes the `european` set (accented Latin, Greek, Cyrillic,
# typographic quotes and the trademark sign) as far as it has the letters:
# with the `basic` set the Pixel, Sketch and mono faces drew "L?schen". A
# face of another product that needs ASCII alone can ask for `basic`.
# The two faces for Japanese and Chinese hold what those languages use and the
# others have not (tools/font-baker/east_asian.py): thousands of characters, so
# in one weight, smaller, and shared by every face (ui::lend_letters).
# To add a typeface, drop its TTF and licence into third_party/fonts, add a
# line here, run `make fonts`, and load the new .huifont where the others are
# loaded (src/main.cpp and host/snapshot_main.cpp).

set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cxx=$(command -v "${HOST_CXX:-clang++}")
mkdir -p "$root/build/host" "$root/assets/fonts"
"$cxx" -std=c++20 -O2 -w "$root/tools/font-baker/bake_font.cpp" -o "$root/build/host/bake_font"
for language in japanese chinese; do
    python3 "$root/tools/font-baker/east_asian.py" "$language" >"$root/build/host/$language.txt"
done
while read -r source output size range atlas set; do
    [[ -n $source ]] || continue
    [[ $set == european || $set == basic ]] || set="$root/build/host/$set.txt"
    "$root/build/host/bake_font" "$root/third_party/fonts/$source" \
        "$root/assets/fonts/$output.huifont" "$size" "$range" "$atlas" "$set"
done <<'FONTS'
Inter-Regular.ttf inter-regular 56 8 2048 european
Inter-SemiBold.ttf inter-semibold 56 8 2048 european
Montserrat-Medium.ttf montserrat-medium 56 8 2048 european
DejaVuSansMono.ttf dejavu-sans-mono 52 8 2048 european
PressStart2P-Regular.ttf press-start-2p 32 4 1024 european
PatrickHand-Regular.ttf patrick-hand 56 8 2048 european
NotoSansJP-Medium.otf noto-sans-jp 32 4 4096 japanese
NotoSansSC-Medium.otf noto-sans-sc 32 4 4096 chinese
FONTS
cp "$root"/third_party/fonts/*-LICENSE.txt "$root/assets/fonts/"
