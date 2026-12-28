#!/usr/bin/env python3
# ORION Media Center - Checks that what was built does not say whose PC it was built on.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""assert() writes the name of its source file into the program, with the folder it is in: the
home folder, and so the user name, of whoever built it. The compilers are told to leave that out
(-ffile-prefix-map, in tooling/prospero-clang18 and the payloads' build.sh). This looks whether
they did, and whether anything else names this PC: it goes through every file of a built app
folder, or of the ZIP of one, for the user name, the home folder and the repository's folder.

All three are asked of the PC, and what is found is shown without them ("<home>/a.c"), so that
its answer can be shown to anyone.

usage: tools/package-check.py FOLDER_OR_ZIP...
"""
import getpass
import os
from pathlib import Path
import pwd
import re
import sys
import zipfile

# Nobody's name. (Libraries ORION is linked with were built by GitHub's "runner".)
SHARED = {"root", "runner", "ubuntu", "user"}
# A shorter user name turns up by chance in 40 MB, or is a word ORION uses: it is looked for
# as the name of a folder only.
STANDS_ALONE = 8
# Stands before each name taken out while a file is gone through; no text has it.
MARK = b"\x00\x01"


def this_pc():
    """What names this PC, by what is shown instead. What can hold another comes first."""
    account = pwd.getpwuid(os.getuid())
    repository = Path(__file__).absolute().parents[1]
    people = {(getpass.getuser(), Path.home()), (account.pw_name, Path(account.pw_dir))}
    people = {(user, home) for user, home in people if user.lower() not in SHARED}
    folders = {
        "repository": {repository, repository.resolve()},
        "home": {home for _, home in people},
    }
    # One right under "/" ("/work" in a container) says nothing of anybody.
    texts = {
        kind: {str(folder) for folder in some if folder.is_absolute() and len(folder.parts) > 2}
        for kind, some in folders.items()
    }
    return {**texts, "user": {user for user, _ in people}}


def pattern(kind, text):
    name = re.escape(text)
    if kind != "user":
        return rf"{name}(?![A-Za-z0-9_-])"
    if len(text) < STANDS_ALONE:
        return rf"(?<=[/\\]){name}(?=[/\\])"
    return rf"(?<![A-Za-z0-9]){name}(?![A-Za-z0-9])"


NAMES = {kind: sorted(texts) for kind, texts in this_pc().items() if texts}
SMALL = [text.encode().lower() for texts in NAMES.values() for text in texts]
ANY = re.compile(
    "|".join(
        f"(?P<{kind}>{'|'.join(pattern(kind, text) for text in texts)})"
        for kind, texts in NAMES.items()
    ).encode(),
    re.IGNORECASE,
)


def masked(data, mark=b""):
    return ANY.sub(lambda name: mark + f"<{name.lastgroup}>".encode(), data)


def naming(data):
    """What in `data` names this PC, each string once, from the name on and without it."""
    small = data.lower()
    if not any(text in small for text in SMALL):
        return []
    found = re.findall(MARK + rb"(<\w+>[ -~\x80-\xff]{0,100})", masked(data, MARK))
    return sorted({string.decode("utf-8", "replace") for string in found})


def files(place):
    """The files of a folder or a ZIP: their names in it, and what they hold."""
    if zipfile.is_zipfile(place):
        with zipfile.ZipFile(place) as archive:
            for entry in archive.infolist():
                if not entry.is_dir():
                    yield entry.filename, archive.read(entry)
    else:
        for path in sorted(Path(place).rglob("*")):
            if path.is_file():
                yield str(path.relative_to(place)), path.read_bytes()


def main(places):
    if not places:
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    looked = wrong = 0
    for place in places:
        before = looked
        shown = masked(os.fsencode(place)).decode("utf-8", "replace")
        for name, data in files(place):
            looked += 1
            for found in naming(name.encode()) + naming(data):
                wrong += 1
                print(f"{shown}: {masked(name.encode()).decode('utf-8', 'replace')}: {found}")
        if looked == before:
            wrong += 1
            print(f"{shown}: nothing to look through")
    if wrong:
        print(f"{wrong} to put right: what is published must not say whose PC built it")
        return 1
    print(f"{looked} files, and none says whose PC built it")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
