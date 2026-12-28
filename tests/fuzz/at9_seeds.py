#!/usr/bin/env python3
# ORION Media Center - Short ATRAC9 songs for the audio fuzz program to start from.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# A song is far longer than the inputs libFuzzer makes: cut to their length
# its data chunk says more than is there, it is refused, and its decoder is
# never reached. These are the first superframes of a whole one, with sizes
# that are right.
"""usage: at9_seeds.py <song.at9> <output folder>"""

import struct
import sys
from pathlib import Path

SUPERFRAMES = (1, 2, 6)


def main() -> int:
    song = Path(sys.argv[1]).read_bytes()
    folder = Path(sys.argv[2])
    chunks = []
    block = 0
    data = b""
    at = 12
    while at + 8 <= len(song):
        kind, size = struct.unpack_from("<4sI", song, at)
        body = song[at + 8 : at + 8 + size]
        if kind == b"data":
            data = body
        else:
            if kind == b"fmt ":
                block = struct.unpack_from("<H", body, 12)[0]
            chunks.append(struct.pack("<4sI", kind, size) + body + b"\0" * (size & 1))
        at += 8 + size + (size & 1)
    if block == 0 or len(data) < block * max(SUPERFRAMES):
        print(f"{sys.argv[1]} is no ATRAC9 song", file=sys.stderr)
        return 1
    for count in SUPERFRAMES:
        part = data[: block * count]
        rest = b"WAVE" + b"".join(chunks) + struct.pack("<4sI", b"data", len(part)) + part
        (folder / f"{count}-superframes.at9").write_bytes(
            struct.pack("<4sI", b"RIFF", len(rest)) + rest
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
