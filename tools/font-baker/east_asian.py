#!/usr/bin/env python3
# ORION Media Center - Lists the characters the Japanese and Chinese fonts are baked with.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""usage: east_asian.py japanese|chinese  (code points in hexadecimal, one a line)

A face of all Chinese characters would be a picture of 80 MB. The national
standards name those that are in use: JIS X 0208 for Japanese (6,355 Kanji);
GB 2312 for simplified Chinese (6,763), and with it the everyday part of
Big5 (5,401) for names of games in traditional Chinese.
"""

import sys


def double_bytes(codec: str, leads: range, trails: range) -> set[int]:
    found = set()
    for lead in leads:
        for trail in trails:
            try:
                text = bytes((lead, trail)).decode(codec)
            except UnicodeDecodeError:
                continue
            if len(text) == 1:
                found.add(ord(text))
    return found


def kept(c: int) -> bool:
    """What the faces for Latin, Greek and Cyrillic have not already."""
    if c < 0x2010 or 0x2500 <= c <= 0x257F or 0xE000 <= c <= 0xF8FF:
        return False  # letters they have, line drawing, places of no meaning
    # Digits and letters as wide as a Kanji are drawn as the plain ones
    # (look_alike in src/core/letters.cpp).
    return not (0xFF10 <= c <= 0xFF19 or 0xFF21 <= c <= 0xFF3A or 0xFF41 <= c <= 0xFF5A)


def main() -> int:
    if len(sys.argv) != 2 or sys.argv[1] not in ("japanese", "chinese"):
        print(__doc__, file=sys.stderr)
        return 2
    trails = range(0xA1, 0xFF)
    if sys.argv[1] == "japanese":
        found = double_bytes("euc_jp", range(0xA1, 0xF5), trails)
        found |= set(range(0xFF61, 0xFFA0))  # the narrow Katakana of old file names
        found |= {0x3094, 0x30F7, 0x30FA, 0xFF5E, 0x301C}
    else:
        found = double_bytes("gb2312", range(0xA1, 0xF8), trails)
        found |= double_bytes("big5", range(0xA1, 0xC7), range(0x40, 0xFF))
        found |= set(range(0x3105, 0x3130))  # Bopomofo
    print("\n".join(f"{c:X}" for c in sorted(filter(kept, found))))
    return 0


if __name__ == "__main__":
    sys.exit(main())
