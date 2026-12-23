#!/usr/bin/env python3
# ORION Media Center - Fuzz programs: whole SMB2 conversations the SMB program starts from.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes the conversations tests/fuzz/smb_fuzz.c starts from.

usage: smb_seeds.py <folder>

A conversation is a byte of flags (1: signed in already, 2: a read-only
share), then messages, each with its length in two bytes before it. Between
them they sign in three ways, browse, read, write, rename and delete, make
folders, talk to the pipe that lists the shares, and chain requests.
"""
import os
import struct
import sys

SESSION = 0x0101010101010101
NDR = bytes([0x04, 0x5D, 0x88, 0x8A, 0xEB, 0x1C, 0xC9, 0x11, 0x9F, 0xE8,
             0x08, 0x00, 0x2B, 0x10, 0x48, 0x60, 0x02, 0, 0, 0])
ANY = b"\xff" * 16  # the file of the request before, in a chain
T = 1  # the first tree a conversation connects


def u16(text):
    return text.encode("utf-16-le")


def fid(number):
    return struct.pack("<QQ", number, number)


def hdr(command, tree=0, flags=0, following=0, message=0, session=SESSION):
    return b"\xfeSMB" + struct.pack("<HHIHHIIQIIQ16s", 64, 1, 0, command, 1, flags, following,
                                    message, 0, tree, session, b"")


def negotiate(dialects=(0x0202, 0x0210)):
    return (hdr(0, session=0) + struct.pack("<HHHHI16sQ", 36, len(dialects), 1, 0, 0, b"g" * 16, 0)
            + b"".join(struct.pack("<H", dialect) for dialect in dialects))


def session_setup(blob, session=0):
    return hdr(1, session=session) + struct.pack("<HBBIIHHQ", 25, 0, 1, 0, 0, 88, len(blob), 0) + blob


def tree_connect(path):
    name = u16(path)
    return hdr(3) + struct.pack("<HHHH", 9, 0, 72, len(name)) + name


def create(tree, name, disposition=1, options=0, access=0x0012019F, flags=0, following=0):
    encoded = u16(name)
    return (hdr(5, tree, flags, following)
            + struct.pack("<HBBIQQIIIIIHHII", 57, 0, 0, 2, 0, 0, access, 0, 7, disposition, options,
                          120, len(encoded), 0, 0) + encoded)


def close(tree, file, flags=1, header_flags=0):
    return hdr(6, tree, header_flags) + struct.pack("<HHI", 24, flags, 0) + file


def read(tree, file, length, offset=0, header_flags=0):
    return (hdr(8, tree, header_flags) + struct.pack("<HBBIQ", 49, 0, 0, length, offset) + file
            + struct.pack("<IIIHHB", 0, 0, 0, 0, 0, 0))


def write(tree, file, data, offset=0):
    return (hdr(9, tree) + struct.pack("<HHIQ", 49, 112, len(data), offset) + file
            + struct.pack("<IIHHI", 0, 0, 0, 0, 0) + data)


def ioctl(tree, file, code, data, most=4096):
    return (hdr(11, tree) + struct.pack("<HHI", 57, 0, code) + file
            + struct.pack("<IIIIIIII", 120, len(data), 0, 0, 0, most, 1, 0) + data)


def query_directory(tree, file, level, pattern="*", flags=0, room=65536, header_flags=0,
                    following=0):
    encoded = u16(pattern)
    return (hdr(14, tree, header_flags, following) + struct.pack("<HBBI", 33, level, flags, 0) + file
            + struct.pack("<HHI", 96, len(encoded), room) + encoded)


def query_info(tree, file, kind, level, room=4096):
    return hdr(16, tree) + struct.pack("<HBBIHHIII", 41, kind, level, room, 0, 0, 0, 0, 0) + file


def set_info(tree, file, level, data, kind=1):
    return hdr(17, tree) + struct.pack("<HBBIHHI", 33, kind, level, len(data), 96, 0, 0) + file + data


def rename_info(name, replace=0):
    encoded = u16(name)
    return struct.pack("<B7sQI", replace, b"", 0, len(encoded)) + encoded


def simple(command, tree=0):
    return hdr(command, tree) + struct.pack("<HH", 4, 0)


def compound(*parts):
    data = b""
    for index, part in enumerate(parts):
        if index + 1 < len(parts):
            padded = part + b"\0" * (-len(part) % 8)
            part = padded[:20] + struct.pack("<I", len(padded)) + padded[24:]
        data += part
    return data


def rpc(kind, body, call=1):
    return struct.pack("<BBBBIHHI", 5, 0, kind, 3, 0x10, 16 + len(body), 0, call) + body


def spnego(ntlm):
    def der(tag, content):
        size = len(content)
        if size < 0x80:
            head = bytes([tag, size])
        elif size < 0x100:
            head = bytes([tag, 0x81, size])
        else:
            head = bytes([tag, 0x82, size >> 8, size & 255])
        return head + content

    ntlm_oid = bytes([0x2B, 0x06, 0x01, 0x04, 0x01, 0x82, 0x37, 0x02, 0x02, 0x0A])
    spnego_oid = bytes([0x2B, 0x06, 0x01, 0x05, 0x05, 0x02])
    first = der(0x30, der(0xA0, der(0x30, der(0x06, ntlm_oid))) + der(0xA2, der(0x04, ntlm)))
    return (der(0x60, der(0x06, spnego_oid) + der(0xA0, first)),
            der(0xA1, der(0x30, der(0xA2, der(0x04, ntlm)) + der(0xA3, der(0x04, b"m" * 16)))))


def type3():
    proof = b"p" * 16 + b"\x01\x01" + b"\0" * 6 + b"t" * 8 + b"c" * 8 + b"\0" * 8
    values = (b"", proof, u16("HOME"), u16("orion"), u16("PC"), b"k" * 16)
    fields = b""
    data = b""
    for value in values:
        fields += struct.pack("<HHI", len(value), len(value), 88 + len(data))
        data += value
    return (b"NTLMSSP\0" + struct.pack("<I", 3) + fields + struct.pack("<I", 0xE2888215)
            + b"\0" * 24 + data)


def conversation(flags, *messages):
    return bytes([flags]) + b"".join(struct.pack("<H", len(m)) + m for m in messages)


def seeds():
    type1 = b"NTLMSSP\0" + struct.pack("<II", 1, 0xE2088297) + b"\0" * 24
    bind = rpc(11, struct.pack("<HHI", 4280, 4280, 0) + struct.pack("<B3s", 1, b"")
               + struct.pack("<HBB", 0, 1, 0) + b"u" * 16 + struct.pack("<I", 3) + NDR)
    shares = rpc(0, struct.pack("<IHH", 64, 0, 15) + b"\0" * 40)
    wrapped, _ = spnego(type1)
    _, wrapped3 = spnego(type3())
    times = struct.pack("<QQQQI4s", 0, 0x01D0000000000000, 0x01D0000000000000, 0, 0, b"")
    return {
        "sign-in-plain": conversation(
            0, negotiate(), session_setup(type1), session_setup(type3(), SESSION)),
        "sign-in-wrapped": conversation(
            0, negotiate((0x0311, 0x0210)), session_setup(wrapped),
            session_setup(wrapped3, SESSION), simple(13)),
        "sign-in-old-hello": conversation(
            0, b"\xffSMB\x72" + b"\0" * 30 + b"\x02NT LM 0.12\0\x02SMB 2.002\0\x02SMB 2.???\0",
            negotiate()),
        "browse": conversation(
            1, negotiate(), tree_connect("\\\\PS5\\usb0"), create(T, "", 1, 1),
            query_directory(T, fid(1), 37), query_directory(T, fid(1), 37),
            query_directory(T, fid(1), 3, "*.txt", 1), query_directory(T, fid(1), 12, "<.b>n", 1),
            query_info(T, fid(1), 1, 18), query_info(T, fid(1), 2, 1), query_info(T, fid(1), 2, 5),
            query_info(T, fid(1), 2, 7), query_info(T, fid(1), 3, 0), query_info(T, fid(1), 1, 9, 6),
            close(T, fid(1)), simple(4, T), simple(2)),
        "files": conversation(
            1, tree_connect("\\\\PS5\\usb0"), create(T, "Games\\moon garden.BIN"),
            read(T, fid(1), 4096), read(T, fid(1), 100, 4990), query_info(T, fid(1), 1, 22),
            query_info(T, fid(1), 1, 34), close(T, fid(1), 0), create(T, "new\\deep.txt", 2),
            create(T, "new.txt", 2), write(T, fid(1), b"hello there"),
            set_info(T, fid(1), 20, struct.pack("<Q", 5)), set_info(T, fid(1), 4, times),
            set_info(T, fid(1), 10, rename_info("Games\\renamed.txt")),
            set_info(T, fid(1), 10, rename_info("..\\up.txt")), set_info(T, fid(1), 13, b"\x01"),
            close(T, fid(1))),
        "folders": conversation(
            1, tree_connect("\\\\ps5\\USB0"), create(T, "Made", 2, 1),
            create(T, "Made\\inner.bin", 5, 0x1040), close(T, fid(2)),
            set_info(T, fid(1), 64, struct.pack("<I", 1)), close(T, fid(1)),
            create(T, "Games", 1, 0x1001), create(T, "notes.txt", 4),
            create(T, "notes.txt:stream", 1), create(T, "a\\..\\..\\b", 3), simple(7, T),
            simple(10, T)),
        "pipe": conversation(
            1, tree_connect("\\\\PS5\\IPC$"), create(T, "srvsvc"), write(T, fid(1), bind),
            read(T, fid(1), 1024), ioctl(T, fid(1), 0x0011C017, shares),
            ioctl(T, fid(1), 0x00060194, b""), write(T, fid(1), shares), read(T, fid(1), 16),
            query_info(T, fid(1), 1, 5), close(T, fid(1))),
        "chained": conversation(
            1, tree_connect("\\\\PS5\\usb0"),
            compound(create(T, "Games", 1, 1), query_directory(T, ANY, 37, "*", 0, 65536, 4),
                     close(T, ANY, 1, 4)),
            compound(create(T, "missing.txt"), close(T, ANY, 1, 4)),
            compound(create(T, "notes.txt"), read(T, ANY, 16, 1 << 20, 4), read(T, ANY, 16, 0, 4),
                     close(T, ANY, 1, 4)),
            create(T, "notes.txt"),
            compound(read(T, fid(1), 8), read(T, ANY, 8, 8, 4), simple(13), close(T, ANY, 1, 4)),
            close(T, ANY, 1, 4),
            compound(simple(13), simple(12), simple(13))),
        "read-only": conversation(
            3, tree_connect("\\\\PS5\\usb0"), create(T, "notes.txt"), write(T, fid(1), b"x"),
            set_info(T, fid(1), 13, b"\x01"), create(T, "made.txt", 2), close(T, fid(1))),
    }


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: smb_seeds.py <folder>")
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    for name, data in seeds().items():
        with open(os.path.join(folder, name), "wb") as target:
            target.write(data)


if __name__ == "__main__":
    main()
