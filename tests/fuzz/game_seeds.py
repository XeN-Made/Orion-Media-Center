#!/usr/bin/env python3
# ORION Media Center - Fuzzing: games' files and lists of them, as a run's starting inputs.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes what the text, the json or the games program starts from: disc
sheets, lists of discs, the names in a folder, a RomM server's page of a game
that is a folder, and a file of each kind a game's ID is read from. The games
are invented.

usage: tests/fuzz/game_seeds.py text|json|games <folder>
"""
import json
import pathlib
import struct
import sys
import zlib

OWN = (
    "# ORION Media Center: a game that is a folder on its server. Its files are in the "
    "folder of its name, and go with it.\n"
)
TEXT = {
    "sheet.cue": 'FILE "Vale (Track 1).bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n'
    '    INDEX 01 00:00:00\r\nFILE "C:\\\\Rips\\\\Vale (Track 2).bin" BINARY\r\n',
    "sheet.gdi": '3\n1 0 4 2352 track01.bin 0\n2 756 0 2352 "track 02.raw" 0\n'
    "3 45000 4 2352 track03.bin 0\n",
    "list.m3u": "#EXTM3U\n./Vale (Disc 1).cue\nVale/Vale (Disc 2).chd|Second\n../Fen.cue\n",
    "own.m3u": OWN + "Vale/Vale (Disc 1).cue\nVale/Vale (Disc 2).cue\n"
    "#+ Vale/Vale (Disc 1).bin\n#+ Vale/extra/map.txt\n#+ ../Fen.bin\n",
    "folder.names": "Vale (USA) (Disc 1).cue\nVale (USA) (Disc 1) (Track 1).bin\n"
    "Vale (USA) (Disc 2).cue\nVale (USA) (Disc 2).bin\nFen.gdi\ntrack01.bin\ntrack02.raw\n"
    "Moor [Disc2of2].ccd\nMoor [Disc2of2].img\nMoor (Europe) (Rev 1).chd\n"
    "1987 - Reed (Side B).fds\n3055 - Reed (E).nds\n",
}


def romm_file(number, name, category="game", folder=""):
    place = "roms/psx/Vale" + folder
    return {
        "id": number,
        "file_name": name,
        "file_path": place,
        "full_path": place + "/" + name,
        "file_size_bytes": 1000 * number,
        "category": category,
        "missing_from_fs": False,
    }


PAGE = {
    "id": 51,
    "fs_name": "Vale",
    "files": [
        romm_file(1, "Vale (Disc 1).cue"),
        romm_file(2, "Vale (Disc 1).bin"),
        romm_file(3, "Vale (Disc 2).chd", ""),
        romm_file(4, "Vale.m3u"),
        romm_file(5, "manual.pdf", "manual", "/manual"),
        romm_file(6, "Vale.rpx", "game", "/code"),
        romm_file(7, "app.xml", None, "/code"),
        {"filename": "older.iso"},
    ],
}


def iso(raw, files):
    """A disc's sectors from the first descriptor (16) on. files: a sector's
    names, each with the place and the size of what it names, or its bytes."""
    sectors = [b"\1CD001\1".ljust(156, b"\0") + record("\0", 17, 2048)]
    for content in files:
        if not isinstance(content, bytes):
            content = b"".join(record(*entry) for entry in content)
        sectors.append(content)
    padded = [data.ljust(2048, b"\0") for data in sectors]
    return b"".join(b"\0" * 24 + data + b"\0" * 280 for data in padded) if raw else b"".join(padded)


def record(name, place, size):
    length = 33 + len(name) + (len(name) + 1) % 2
    data = struct.pack("<BB", length, 0) + struct.pack("<I", place) + struct.pack(">I", place)
    data += struct.pack("<I", size) + struct.pack(">I", size) + b"\0" * 14
    return (data + bytes([len(name)]) + name.encode()).ljust(length, b"\0")


def sfo(key, value):
    table = struct.pack("<HHIII", 0, 0x0204, len(value) + 1, len(value) + 1, 0)
    keys = key + b"\0"
    head = struct.pack("<4sIIII", b"\0PSF", 0x101, 36, 36 + len(keys), 1)
    return head + table + keys + value + b"\0"


def xbox_disc():
    # The volume (sector 32), its root folder (33) with one name in it, and the
    # program (34).
    volume = b"MICROSOFT*XBOX*MEDIA" + struct.pack("<II", 33, 2048)
    name = b"default.xex"
    entry = struct.pack("<HHIIBB", 0, 0, 34, len(XEX), 0, len(name)) + name
    return b"".join(data.ljust(2048, b"\0") for data in (volume, entry, XEX))


def zipped(name, data):
    squeezer = zlib.compressobj(9, zlib.DEFLATED, -15)
    packed = squeezer.compress(data) + squeezer.flush()
    crc = zlib.crc32(data)
    head = struct.pack(
        "<IHHHHHIIIHH", 0x04034B50, 20, 0, 8, 0, 0, crc, len(packed), len(data), len(name), 0
    )
    return head + name + packed


XEX = b"XEX2".ljust(20, b"\0") + struct.pack(">III", 1, 0x00040006, 40) + b"\0" * 20 + b"\x4d\x53\x07\xd9"
STFS = b"LIVE".ljust(0x344, b"\0") + struct.pack(">I", 0x7000)
STFS = STFS.ljust(0x360, b"\0") + b"\x4d\x53\x07\xd9"
STFS = STFS.ljust(0x411, b"\0") + "Moss".encode("utf-16-be")
NDS = b"MOSS".ljust(12, b"\0") + b"AQBE01" + b"\0" * 64
NCCH = (b"\0" * 0x100 + b"NCCH").ljust(0x150, b"\0") + b"CTR-P-AQBE" + b"\0" * 8
NCSD = ((b"\0" * 0x100 + b"NCSD").ljust(0x120, b"\0") + struct.pack("<I", 1)).ljust(0x200, b"\0")
BOOT = b"BOOT = cdrom:\\SLES_900.01;1\r\nTCB = 4\r\n"
PS1 = [[("SYSTEM.CNF;1", 18, len(BOOT)), ("SLES_900.01;1", 19, 2048)], BOOT]
PS3 = [
    [("PS3_DISC.SFB;1", 20, 512), ("PS3_GAME", 18, 2048)],
    [("LICDIR", 21, 2048), ("PARAM.SFO;1", 19, 64)],
    sfo(b"TITLE_ID", b"BLES90001"),
]
# In the order of the program's kinds: its first byte says which.
GAMES = [
    iso(False, PS1),
    iso(True, PS1),
    b'FILE "C:\\Rips\\disc.bin" BINARY\r\n  TRACK 01 MODE2/2352\r\n',
    b"\0PBP".ljust(0x28, b"\0") + sfo(b"DISC_ID", b"SLES90001"),
    iso(False, PS3),
    xbox_disc(),
    XEX,
    STFS.ljust(0x1711, b"\0"),
    NDS,
    zipped(b"Moss.nds", NDS),
    NCSD + NCCH,
    NCCH,
    b'<menu><product_code type="string">WUP-P-AQBE</product_code>'
    b'<company_code type="string">0001</company_code></menu>',
]


def main():
    kind, folder = sys.argv[1], pathlib.Path(sys.argv[2])
    folder.mkdir(parents=True, exist_ok=True)
    if kind == "games":
        for number, data in enumerate(GAMES):
            (folder / f"game-{number}").write_bytes(bytes([number]) + data)
    elif kind == "text":
        for name, text in TEXT.items():
            (folder / ("game-" + name)).write_bytes(text.encode())
    else:
        (folder / "game-page.json").write_text(json.dumps(PAGE), encoding="utf-8")


if __name__ == "__main__":
    main()
