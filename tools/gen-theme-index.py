#!/usr/bin/env python3
# ORION Media Center - Lists the shared themes in themes/ as themes/index.tsv.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""ORION's theme browser (Settings, Appearance, Browse themes) reads
themes/index.tsv to know which themes there are: a line each, with the file,
its name, its author and its description. This writes that file from the
.theme files beside it. With --check it writes nothing and fails when the
index is out of date or a theme breaks a rule of themes/README.md.

    python3 tools/gen-theme-index.py            # rewrite themes/index.tsv
    python3 tools/gen-theme-index.py --check    # what make lint runs
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
THEMES = ROOT / "themes"
INDEX = THEMES / "index.tsv"
HEADER = "# file\tname\tauthor\tdescription (tools/gen-theme-index.py writes this file)\n"
FILE_NAME = re.compile(r"[a-z0-9-]{1,40}\.theme")
LIMIT = 64 * 1024


def without_comment(line):
    """The line as ORION reads it: no "# comment" (a colour is not one)."""
    line = line.strip()
    if not line or line[0] in "#;" or line.startswith("//"):
        return ""
    return re.split(r"\s#(?=\s|$)", line, maxsplit=1)[0].strip()


def header_of(path):
    """The keys written before the first [section]."""
    keys = {}
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = without_comment(raw)
        if line.startswith("["):
            break
        if "=" in line:
            key, value = line.split("=", 1)
            value = value.strip()
            if len(value) >= 2 and value[0] == '"' and value[-1] == '"':
                value = value[1:-1]
            keys[key.strip()] = value
    return keys


def theme_id(name):
    """The id ORION makes from a name: "Nebula Noir!" is "nebula-noir"."""
    return re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")


def main():
    problems = []
    lines = [HEADER]
    for path in sorted(THEMES.glob("*.theme")):
        keys = header_of(path)
        name = keys.get("name", "")
        expected = keys.get("id") or theme_id(name)
        if not FILE_NAME.fullmatch(path.name):
            problems.append(f"{path.name}: a file is 1-40 lowercase letters, digits and -, then .theme")
        if not 1 <= len(name) <= 40:
            problems.append(f"{path.name}: name must be 1-40 characters")
        if path.stem != expected:
            problems.append(f"{path.name}: the file must be called {expected}.theme, after its name")
        if path.stat().st_size > LIMIT:
            problems.append(f"{path.name}: over 64 KiB")
        fields = [path.name, name, keys.get("author", ""), keys.get("description", "")]
        if any("\t" in field or len(field) > 120 for field in fields):
            problems.append(f"{path.name}: name, author and description are at most 120 characters, no tabs")
        lines.append("\t".join(fields) + "\n")
    text = "".join(lines)
    if "--check" in sys.argv[1:]:
        current = INDEX.read_text(encoding="utf-8") if INDEX.is_file() else ""
        if current != text:
            problems.append("themes/index.tsv is out of date: run python3 tools/gen-theme-index.py")
    else:
        INDEX.write_text(text, encoding="utf-8", newline="\n")
    for problem in problems:
        print(problem, file=sys.stderr)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
