#!/usr/bin/env python3
# ORION Media Center - Which firmwares the helper programs start on.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""The programs in payload/ start through the payload SDK's crt1.o, which knows every firmware by
its number. ORION 1.3 was built with one that stopped at 13.60: on a console with 14.42 the ELF
loader took the launch helper, ORION closed for it, and no game started. This runs that check of
the crt1.o the programs are linked with, on this PC (payload_start.c)."""

from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
START = ROOT / ".deps/native/ps5-payload-sdk/target/lib/crt1.o"
COMPILER = shutil.which("clang-18") or shutil.which("clang")
OBJCOPY = shutil.which("objcopy") or shutil.which("llvm-objcopy")

# One of each line of the SDK's table, and all of the newest: a player had each of those.
KNOWN = """1.00 1.14 2.00 2.70 3.00 3.21 4.03 4.51 5.50 6.02 6.50 7.61 8.60 9.05 9.60 10.01 10.60 11.60
12.02 12.70 13.20 13.42 13.60 14.00 14.10 14.20 14.22 14.23 14.40 14.42""".split()


@unittest.skipUnless(START.is_file(), "the payload SDK is not there (make deps)")
@unittest.skipUnless(COMPILER and OBJCOPY, "clang and objcopy are needed")
class PayloadStartTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = tempfile.TemporaryDirectory()
        there = Path(cls.folder.name)
        # Its entry point and the program it starts have the names of this PC's.
        renamed = ["--redefine-sym", "_start=payload_start", "--redefine-sym", "main=payload_main"]
        subprocess.run([OBJCOPY, *renamed, str(START), str(there / "start.o")], check=True)
        cls.program = there / "payload_start"
        subprocess.run(
            [COMPILER, "-O1", "-Wall", "-Wextra", "-Werror", "-no-pie", "-o", str(cls.program),
             str(ROOT / "tests/payload_start.c"), str(there / "start.o")],
            check=True,
        )

    @classmethod
    def tearDownClass(cls):
        cls.folder.cleanup()

    def start(self, *firmwares):
        numbers = [firmware.replace(".", "") for firmware in firmwares]
        run = subprocess.run([str(self.program), *numbers], check=True, capture_output=True, text=True)
        return run.stdout.splitlines()

    def test_the_helper_programs_start_on_every_known_firmware(self):
        self.assertEqual(self.start(*KNOWN), [f"{firmware} starts" for firmware in KNOWN])

    def test_on_an_unknown_firmware_they_say_so_and_end(self):
        log = "/data/orion/launch-helper.txt"
        said = "is not known to this program: it did not run"
        self.assertEqual(
            self.start("14.60", "15.02", "9.99"),
            [f"14.60 ends 78: {log}: 1798381537  start   firmware 14.60 {said}",
             f"15.02 ends 78: {log}: 1798381537  start   firmware 15.02 {said}",
             f"9.99 ends 78: {log}: 1798381537  start   firmware 09.99 {said}"],
        )

    def test_orion_looks_for_what_they_say(self):
        source = (ROOT / "src/orion/helper_watch.cpp").read_text(encoding="utf-8")
        before, after = re.search(
            r'kFirmware\[\] = "([^"]+)";.*?kNotKnown\[\] = "([^"]+)";', source, re.DOTALL).groups()
        self.assertIn(f"{before}15.02{after}", self.start("15.02")[0])


if __name__ == "__main__":
    unittest.main()
