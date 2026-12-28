#!/usr/bin/env python3
# ORION Media Center - The art server: covers, discs and cartridges from ScreenScraper, kept.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
"""A small server between ORION and ScreenScraper.

ScreenScraper answers only to a developer login, which cannot be in an
open-source app. This server holds the login, asks ScreenScraper for a
game's case art by its system and name, and keeps every picture it fetched
(and every "it has none") in a folder, so each is asked for once whoever
wants it afterwards.

    SCREENSCRAPER_DEVID=... SCREENSCRAPER_DEVPASSWORD=... \\
        python3 art_server.py --cache /var/lib/orion-art --port 8787

With THEGAMESDB_KEY set too, a back or front ScreenScraper has not is
looked for at TheGamesDB, which answers to a key of its own, so often a
month.

Put it behind a web server that speaks HTTPS (docs/platform/ART_SERVER.md).

    GET /v1/cover?system=<system>&name=<game>&kind=back|side|front|texture|media
        200 the picture (PNG or JPEG), 404 none, 429 asked too often, 503 try later;
        with &sure=1, 424 in place of a 404 when a source did not answer
    GET /v1/health
        200 "ok" and what is kept
    GET /browse/            (only with --browse)
        a page to look through what is kept: browse.html, beside this file

Needs Python 3.9 or newer, nothing else.
"""

from __future__ import annotations

import argparse
import contextlib
import hashlib
import http.client
import json
import os
import re
import shutil
import sys
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

API = "https://api.screenscraper.fr/api2/"
SOFTWARE = "ORION-Media-Center"

# ScreenScraper's name for each kind of picture ORION asks for.
KINDS = {
    "back": "box-2D-back",
    "side": "box-2D-side",
    "front": "box-2D",
    "texture": "box-texture",
    "media": "support-2D",  # the disc or the cartridge itself, cut out
}
# The kinds a game kept by an older server was looked through for.
FIRST_TYPES = ["box-2D-back", "box-2D-side", "box-2D", "box-texture"]

# TheGamesDB: the second source, asked for the backs and fronts ScreenScraper
# has not. Its numbers for the systems it is asked about.
GAMES_API = "https://api.thegamesdb.net/v1.1/"
GAMES_SYSTEMS = {
    "ps4": 4919,
    "ps5": 4980,
    "Sony - PlayStation": 10,
    "Sony - PlayStation 2": 11,
    "Sony - PlayStation 3": 12,
    "Sony - PlayStation Portable": 13,
    "Sony - PlayStation Vita": 39,
    "Nintendo - GameCube": 2,
    "Nintendo - Wii": 9,
    "Nintendo - Wii U": 38,
    "Nintendo - Nintendo DS": 8,
    "Nintendo - Nintendo 3DS": 4912,
    "Nintendo - Switch": 4971,
    "Nintendo - Switch 2": 5021,
    "Microsoft - Xbox": 14,
    "Microsoft - Xbox 360": 15,
    "Sega - Dreamcast": 16,
    "Sega - Saturn": 17,
}
GAMES_KINDS = {"back": "back", "front": "front"}  # its "side" of a box, by ORION's kind
GAMES_REST = 3600  # after it did not answer: not asked for so long
GAMES_MONTH = 31 * 24 * 3600  # the longest it is left alone for its spent allowance

# ScreenScraper's numbers for the systems, by the name ORION knows them by
# (the libretro database's; "ps4" and "ps5" are the console's own games).
# The names beside them find the number again in ScreenScraper's own list
# when it can be read, so a number that changed there is not trusted here.
SYSTEMS = {
    "ps4": (60, ["Playstation 4"]),
    "ps5": (284, ["Playstation 5"]),
    "Sony - PlayStation": (57, ["Playstation"]),
    "Sony - PlayStation 2": (58, ["Playstation 2"]),
    "Sony - PlayStation 3": (59, ["Playstation 3"]),
    "Sony - PlayStation Portable": (61, ["PSP"]),
    "Sony - PlayStation Vita": (62, ["PS Vita"]),
    "Nintendo - Nintendo Entertainment System": (3, ["NES"]),
    "Nintendo - Family Computer Disk System": (106, ["Family Computer Disk System"]),
    "Nintendo - Super Nintendo Entertainment System": (4, ["Super Nintendo"]),
    "Nintendo - Nintendo 64": (14, ["Nintendo 64"]),
    "Nintendo - GameCube": (13, ["GameCube"]),
    "Nintendo - Wii": (16, ["Wii"]),
    "Nintendo - Wii U": (18, ["Wii U"]),
    "Nintendo - Switch": (225, ["Switch"]),
    "Nintendo - Switch 2": (296, ["Switch 2", "Nintendo Switch 2"]),
    "Nintendo - Virtual Boy": (11, ["Virtual Boy"]),
    "Nintendo - Pokemon Mini": (211, ["Pokemon mini"]),
    "Nintendo - Game Boy": (9, ["Game Boy"]),
    "Nintendo - Game Boy Color": (10, ["Game Boy Color"]),
    "Nintendo - Game Boy Advance": (12, ["Game Boy Advance"]),
    "Nintendo - Nintendo DS": (15, ["Nintendo DS"]),
    "Nintendo - Nintendo 3DS": (17, ["Nintendo 3DS"]),
    "Sega - Master System - Mark III": (2, ["Master System"]),
    "Sega - Mega Drive - Genesis": (1, ["Megadrive", "Genesis"]),
    "Sega - Game Gear": (21, ["Game Gear"]),
    "Sega - Mega-CD - Sega CD": (20, ["Mega-CD", "Sega CD"]),
    "Sega - 32X": (19, ["Megadrive 32X", "32X"]),
    "Sega - Saturn": (22, ["Saturn"]),
    "Sega - Dreamcast": (23, ["Dreamcast"]),
    "Sega - Naomi": (56, ["Naomi"]),
    "Sega - SG-1000": (109, ["SG-1000"]),
    "Microsoft - Xbox": (32, ["Xbox"]),
    "Microsoft - Xbox 360": (33, ["Xbox 360"]),
    "NEC - PC Engine - TurboGrafx 16": (31, ["PC Engine"]),
    "NEC - PC Engine CD - TurboGrafx-CD": (114, ["PC Engine CD-Rom"]),
    "NEC - PC Engine SuperGrafx": (105, ["PC Engine SuperGrafx"]),
    "NEC - PC-FX": (72, ["PC-FX"]),
    "SNK - Neo Geo Pocket": (25, ["Neo-Geo Pocket"]),
    "SNK - Neo Geo Pocket Color": (82, ["Neo-Geo Pocket Color"]),
    "SNK - Neo Geo CD": (70, ["Neo-Geo CD"]),
    "FBNeo - Arcade Games": (75, ["Mame", "Arcade"]),
    "MAME": (75, ["Mame", "Arcade"]),
    "SNK - Neo Geo": (142, ["Neo-Geo"]),
    "Sega - Naomi 2": (230, ["Naomi 2"]),
    "Atomiswave": (53, ["Atomiswave"]),
    "The 3DO Company - 3DO": (29, ["3DO"]),
    "Bandai - WonderSwan": (45, ["WonderSwan"]),
    "Bandai - WonderSwan Color": (46, ["WonderSwan Color"]),
    "Commodore - 64": (66, ["Commodore 64"]),
    "Commodore - Amiga": (64, ["Amiga"]),
    "Atari - 2600": (26, ["Atari 2600"]),
    "Atari - Lynx": (28, ["Lynx"]),
    # Those only a playlist or a core of RetroArch's names.
    "Amstrad - CPC": (65, ["CPC"]),
    "Amstrad - GX4000": (87, ["GX4000"]),
    "Atari - 5200": (40, ["Atari 5200"]),
    "Atari - 7800": (41, ["Atari 7800"]),
    "Atari - 8-bit Family": (43, ["Atari 8bit"]),
    "Atari - Jaguar": (27, ["Jaguar"]),
    "Atari - Jaguar CD": (171, ["Jaguar CD"]),
    "Atari - ST": (42, ["Atari ST"]),
    "Casio - Loopy": (98, ["Loopy"]),
    "Casio - PV-1000": (74, ["PV-1000"]),
    "Coleco - ColecoVision": (48, ["Colecovision"]),
    "Commodore - CD32": (130, ["Amiga CD32"]),
    "Commodore - CDTV": (129, ["Amiga CDTV"]),
    "Commodore - PET": (240, ["PET"]),
    "Commodore - Plus-4": (99, ["Plus/4"]),
    "Commodore - VIC-20": (73, ["Vic-20"]),
    "DOS": (135, ["PC Dos"]),
    "Emerson - Arcadia 2001": (94, ["Arcadia 2001"]),
    "Entex - Adventure Vision": (78, ["Adventure Vision"]),
    "Epoch - Super Cassette Vision": (67, ["Super Cassette Vision"]),
    "Fairchild - Channel F": (80, ["Channel F"]),
    "Funtech - Super Acan": (100, ["Super A'can"]),
    "GCE - Vectrex": (102, ["Vectrex"]),
    "GamePark - GP32": (101, ["GP32"]),
    "Handheld Electronic Game": (52, ["Game & Watch"]),
    "Hartung - Game Master": (103, ["Game Master"]),
    "Magnavox - Odyssey2": (104, ["Magnavox Odyssey2"]),
    "Mattel - Intellivision": (115, ["Intellivision"]),
    "Microsoft - MSX": (113, ["MSX"]),
    "Microsoft - MSX2": (116, ["MSX2"]),
    "NEC - PC-88": (221, ["NEC PC-8801"]),
    "NEC - PC-98": (208, ["NEC PC-9801"]),
    "Nintendo - Nintendo 64DD": (122, ["Nintendo 64DD"]),
    "Nintendo - Nintendo DSi": (15, ["Nintendo DSi"]),
    "Nintendo - Satellaview": (107, ["Satellaview"]),
    "Nintendo - Sufami Turbo": (108, ["Sufami Turbo"]),
    "Philips - CD-i": (133, ["CD-i"]),
    "Philips - Videopac": (104, ["Philips Videopac"]),
    "ScummVM": (123, ["ScummVM"]),
    "Sega - PICO": (250, ["Sega Pico"]),
    "Sharp - X1": (220, ["Sharp X1"]),
    "Sharp - X68000": (79, ["Sharp X68000"]),
    "Sinclair - ZX 81": (77, ["ZX81"]),
    "Sinclair - ZX Spectrum": (76, ["ZX Spectrum"]),
    "Spectravideo - SVI-318 - SVI-328": (218, ["Spectravideo"]),
    "Thomson - MOTO": (141, ["Thomson MO/TO"]),
    "Tiger - Game.com": (121, ["Tiger Game.com"]),
    "VTech - CreatiVision": (241, ["CreatiVision"]),
    "VTech - V.Smile": (120, ["VTech V.Smile"]),
    "Watara - Supervision": (207, ["Watara Supervision"]),
}

# The systems whose games are files called by the short name of their set,
# a few letters that are like no title: ScreenScraper knows the files.
ARCADE = {
    "FBNeo - Arcade Games", "MAME", "SNK - Neo Geo", "Sega - Naomi", "Sega - Naomi 2", "Atomiswave",
}
SET_NAME = re.compile(r"[A-Za-z0-9_]{2,16}(?:\.[A-Za-z0-9]{2,4})?")

# The region a file name says ("(USA)", "(Europe)"), as ScreenScraper names
# regions; then the ones to fall back on.
NAME_REGIONS = [
    ("usa", "us"),
    ("europe", "eu"),
    ("japan", "jp"),
    ("world", "wor"),
    ("france", "fr"),
    ("germany", "de"),
    ("spain", "sp"),
    ("italy", "it"),
    ("uk", "uk"),
    ("australia", "au"),
    ("korea", "kr"),
    ("brazil", "br"),
]
FALLBACK_REGIONS = ["wor", "us", "eu", "uk", "jp", "ss"]

NOT_FOUND_FOR = 30 * 24 * 3600  # a game or picture ScreenScraper has not: asked again after
LIST_FOR = 7 * 24 * 3600  # its list of systems
SEARCH = 2  # the way games are searched for: a miss by an older way is not believed
MARKS = re.compile("[™®©]")  # trade mark signs in a console title's name
BROWSE_FOR = 30 # the browser's list of what is kept: counted again after
HEALTH_FOR = 30  # the health page's count of pictures: counted again after
# A request's wait for its turn to ask a source, in seconds, then "try
# later": ORION gives an answer a minute, and a picture not kept yet takes up
# to three turns.
WAIT_FOR = 20
MAX_WAITING = 32  # requests that may wait so at once: one more is told "try later" at once
# A kept picture's file name: system, game, ScreenScraper's kind, region.
PICTURE_NAME = re.compile(
    r"^(t?\d+)-([A-Za-z0-9_]+)-(%s)-(\w+)\.(?:png|jpg)$"
    % "|".join(sorted(KINDS.values(), key=len, reverse=True))
)
MAX_PICTURE = 8 << 20
MAX_NAME = 200
# How high a picture is asked for, in pixels: a disc is never shown as large
# as a cover.
HEIGHTS = {"support-2D": 512}
HEIGHT = 1024


class TryLater(Exception):
    """ScreenScraper is closed, busy, or refused the login: nothing to keep."""


class CannotSay(Exception):
    """ScreenScraper has it not, and TheGamesDB, which may, did not answer."""


def plain(text: str) -> str:
    """A name as it is compared: no accents, case, tags or punctuation."""
    text = unicodedata.normalize("NFKD", MARKS.sub(" ", text))
    text = "".join(c for c in text if not unicodedata.combining(c)).lower()
    text = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", text)
    text = re.sub(r"\.[a-z0-9]{2,4}$", "", text.strip())
    text = text.replace("&", " and ")
    return " ".join(re.findall(r"[a-z0-9]+", text))


def search_words(name: str) -> str:
    """What is typed into ScreenScraper's search: the name without its tags."""
    text = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", MARKS.sub(" ", name))
    text = re.sub(r"\.[A-Za-z0-9]{2,4}$", "", text.strip())
    return " ".join(text.split())


def search_tries(name: str) -> list[str]:
    """What to search for, in turn, until a game is found: the name, then
    parts of it. ScreenScraper's search wants its own spelling ("Horizon II:
    Forbidden West", "UFC 5"), which a part of the name still finds."""
    whole = search_words(name)
    words = whole.split()
    tries = [whole]
    if len(words) >= 3:
        tries += [" ".join(words[1:]), " ".join(words[-2:])]
    if len(words) >= 2:
        tries.append(words[0])
    kept: list[str] = []
    for words_ in tries:
        if len(words_) >= 4 and words_.lower() not in ("the ", "the") and words_ not in kept:
            kept.append(words_)
    return kept or [whole]


def regions_for(name: str) -> list[str]:
    """The regions to take a picture from, the game's own first."""
    tags = " ".join(re.findall(r"\(([^)]*)\)", name)).lower()
    wanted = [region for word, region in NAME_REGIONS if word in tags]
    return wanted + [region for region in FALLBACK_REGIONS if region not in wanted]


def disc_number(name: str) -> str:
    """Which disc of a game a file is ("(Disc 2)", "CD2", "[Disc2of4]"); "" when not said."""
    said = re.search(r"(?<![a-z])(?:disc|disk|cd|dvd)[ _-]*0*(\d{1,2})(?:of\d+)?(?![a-z0-9])",
                     name, re.I)
    return said.group(1) if said else ""


def media_of(game: dict) -> list[list[str]]:
    """The pictures of a game of ScreenScraper's ORION can ask for: kind and
    region, with which disc of several it is behind that ("us[2]")."""
    return [
        [str(m.get("type", "")),
         str(m.get("region") or "") + ("[%s]" % m["support"] if m.get("support") else "")]
        for m in game.get("medias", [])
        if m.get("type") in KINDS.values()
    ]


def system_of(game: dict, asked: int) -> int:
    """The number of the system ScreenScraper has a game under. An arcade game
    is asked for as one and is its board's, and only under that number does it
    hand out its pictures."""
    try:
        return int(game["systeme"]["id"])
    except (KeyError, TypeError, ValueError):
        return asked


def in_order(places: list[str], name: str) -> list[tuple[str, str]]:
    """Where a game has a kind of picture (media_of), as region and disc, the
    one to take first: of the disc in hand, then of the game's own region. A
    game on one disc has no number, or a 1."""
    disc = disc_number(name)
    mine = {"", "1"} if disc in ("", "1") else {disc}
    pictures = [(place.partition("[")[0], place.partition("[")[2].rstrip("]")) for place in places]
    regions = regions_for(name)
    regions += [region for region, _ in pictures if region not in regions]
    return sorted(pictures, key=lambda p: (p[1] not in mine, regions.index(p[0]), p[1]))


def http_get(url: str, limit: int) -> tuple[int, bytes]:
    """A page's status and body; ScreenScraper's refusals come back as statuses.
    An answer that broke off on the way is no answer (TryLater)."""
    request = urllib.request.Request(url, headers={"User-Agent": SOFTWARE})
    try:
        with urllib.request.urlopen(request, timeout=40) as answer:
            body = answer.read(limit + 1)
            # Read up to a limit, a body shorter than the length it came with
            # is handed over with nothing said: a picture cut off by a dropped
            # line would be kept for good as if it were whole.
            promised = answer.headers.get("Content-Length", "")
            if promised.isdigit() and len(body) < min(int(promised), limit + 1):
                raise TryLater("the answer broke off at %d of %s bytes" % (len(body), promised))
            return answer.status, body
    except urllib.error.HTTPError as error:
        with error:  # it holds the connection
            try:
                return error.code, error.read(4096)
            except (http.client.HTTPException, OSError):
                return error.code, b""  # the status says enough
    # HTTPException: a line that dropped in the middle of the status or of a
    # chunked body is none of the others, and left uncaught it ended the
    # player's connection with no answer at all.
    except (urllib.error.URLError, http.client.HTTPException, OSError) as error:
        raise TryLater(str(error) or type(error).__name__) from error


class Limiter:
    """So many requests an hour from one address; the oldest are forgotten."""

    def __init__(self, per_hour: int):
        self.per_hour = per_hour
        self.lock = threading.Lock()
        self.seen: dict[str, list[float]] = {}

    def allow(self, who: str, now: float | None = None) -> bool:
        now = time.time() if now is None else now
        with self.lock:
            times = [t for t in self.seen.get(who, []) if now - t < 3600]
            if len(times) >= self.per_hour:
                self.seen[who] = times
                return False
            times.append(now)
            self.seen[who] = times
            if len(self.seen) > 20000:  # addresses not heard from lately
                self.seen = {k: v for k, v in self.seen.items() if now - v[-1] < 3600}
            return True


class ArtServer:
    """Finds a game's pictures at ScreenScraper and keeps what it finds."""

    def __init__(self, cache: Path, login: dict[str, str], get=http_get, clock=time.time,
                 games_key: str = ""):
        self.cache = cache
        self.login = login
        self.games_key = games_key  # TheGamesDB's; empty: it is not asked
        self.games_asked = 0
        self.games_left: int | None = None  # what it says is left of the month's allowance
        # Until when it is left alone, its searches and its pictures each:
        # only a search costs of the allowance.
        self.games_rest = {"search": 0.0, "picture": 0.0}
        self.games_spent = False  # the searches rest for want of an allowance
        self.get = get
        self.clock = clock
        self.pause = time.sleep
        # One request to ScreenScraper at a time: a login has few threads.
        self.upstream = threading.Lock()
        self.wait_for = WAIT_FOR
        self.max_waiting = MAX_WAITING
        self.waiting = 0  # requests waiting for that turn now
        self.waiting_lock = threading.Lock()
        self.system_ids: dict[str, int] | None = None
        self.asked = 0
        self.listed: tuple[float, bytes] | None = None  # the browser's list, and when
        self.counted: tuple[float, int] | None = None  # the pictures kept, and when
        (cache / "games").mkdir(parents=True, exist_ok=True)
        (cache / "pictures").mkdir(parents=True, exist_ok=True)

    # -- ScreenScraper -----------------------------------------------------

    def api(self, page: str, fields: dict[str, str]) -> str:
        query = {"softname": SOFTWARE, **self.login, **fields}
        return API + page + "?" + urllib.parse.urlencode(query)

    @contextlib.contextmanager
    def turn(self):
        """A turn at asking a source, one request at a time. The wait for it
        has an end, in seconds and in how many wait: a source may take forty
        seconds to answer, twice, and every request that came meanwhile once
        waited behind it with a thread and a connection of its own, however
        many came. Raises TryLater in place of a turn that did not come."""
        with self.waiting_lock:
            if self.waiting >= self.max_waiting:
                raise TryLater("too many are waiting already")
            self.waiting += 1
        try:
            mine = self.upstream.acquire(timeout=self.wait_for)
        finally:
            with self.waiting_lock:
                self.waiting -= 1
        if not mine:
            raise TryLater("waited too long for a turn")
        try:
            yield
        finally:
            self.upstream.release()

    def ask(self, url: str, limit: int) -> tuple[int, bytes]:
        if not self.login.get("devid"):
            raise TryLater("no ScreenScraper login is set")
        with self.turn():
            # Busy for a moment (429, a 5xx, the line dropping): once more
            # after a breath, before a whole run of a console is given up.
            for attempt in (0, 1):
                self.asked += 1
                try:
                    status, body = self.get(url, limit)
                except TryLater:
                    if attempt:
                        raise
                    status, body = 599, b""
                if attempt or not (status == 429 or status >= 500):
                    break
                self.pause(4)
        # 404: it has no such game. Everything else that is not 200 is
        # ScreenScraper closed, busy, over its quota or refusing the login.
        if status not in (200, 404):
            raise TryLater("ScreenScraper answered %d" % status)
        if len(body) > limit:
            raise TryLater("ScreenScraper sent too much")
        return status, body

    def system_id(self, system: str) -> int | None:
        known = SYSTEMS.get(system)
        if known is None:
            return None
        number, names = known
        listed = self.listed_systems()
        for name in names:
            if plain(name) in listed:
                return listed[plain(name)]
        return number

    def listed_systems(self) -> dict[str, int]:
        """ScreenScraper's own list, name to number; kept a week. Empty when
        it cannot be read: the numbers written above stand in."""
        if self.system_ids is not None:
            return self.system_ids
        path = self.cache / "systems.json"
        try:
            if self.clock() - path.stat().st_mtime < LIST_FOR:
                self.system_ids = json.loads(path.read_text(encoding="utf-8"))
                return self.system_ids
        except (OSError, ValueError):
            pass
        found: dict[str, int] = {}
        try:
            status, body = self.ask(self.api("systemesListe.php", {"output": "json"}), 32 << 20)
            systems = json.loads(body)["response"]["systemes"] if status == 200 else []
            for entry in systems:
                names = entry.get("noms", {})
                for key in ("nom_eu", "nom_us", "nom_jp", "noms_commun"):
                    for name in str(names.get(key, "")).split(","):
                        if name.strip():
                            found.setdefault(plain(name), int(entry["id"]))
            if found:
                write_atomic(path, json.dumps(found).encode("utf-8"))
        except (TryLater, ValueError, KeyError, TypeError):
            found = {}
        self.system_ids = found
        return found

    def find_game(self, system: str, name: str, media: str = "") -> dict | None:
        """The game's number and its pictures (media_of), or None when
        ScreenScraper has no such game. Kept, found or not. A game kept before
        there was the kind (media) asked for is looked through once more."""
        number = self.system_id(system)
        if number is None:
            return None
        wanted = plain(name)
        if not wanted:
            return None
        key = hashlib.sha256(("%d\n%s" % (number, wanted)).encode("utf-8")).hexdigest()
        path = self.cache / "games" / (key + ".json")
        try:
            kept = json.loads(path.read_text(encoding="utf-8"))
            # A miss by an older way of searching is searched for again.
            fresh = kept.get("v") == SEARCH and self.clock() - kept.get("at", 0) < NOT_FOUND_FOR
            if kept.get("id") and media and media not in kept.get("types", FIRST_TYPES):
                return self.look_through(path, kept)
            if kept.get("id") or fresh:
                return kept if kept.get("id") else None
        except (OSError, ValueError):
            pass
        game = None
        if system in ARCADE and SET_NAME.fullmatch(name):
            game = self.one_game({"systemeid": str(number), "romtype": "rom", "romnom": name})
            if game is None:
                raise TryLater("ScreenScraper's answer is not a game")
        game = game or self.search(number, name, wanted)
        record = {"at": self.clock(), "system": number, "v": SEARCH}
        if game is not None:
            record["system"] = system_of(game, number)
            record["id"] = str(game.get("id", ""))
            # For the browser: what the game is called, and the system as
            # ORION named it.
            record["name"] = game_name(game)
            record["asked"] = system
            record["media"] = media_of(game)
            record["types"] = list(KINDS.values())
        write_atomic(path, json.dumps(record).encode("utf-8"))
        return record if record.get("id") else None

    def search(self, number: int, name: str, wanted: str) -> dict | None:
        """The game of that name (wanted: plain()) among a system's, found by
        ScreenScraper's search."""
        for words in search_tries(name):
            status, body = self.ask(
                self.api(
                    "jeuRecherche.php",
                    {"output": "json", "systemeid": str(number), "recherche": words},
                ),
                32 << 20,
            )
            game = pick_game(body, wanted) if status == 200 else None
            if game is not None:
                return game
        return None

    def one_game(self, which: dict[str, str]) -> dict | None:
        """The one game ScreenScraper knows by a number or by the name of its
        file, all it says of it; {} when it has none, None when the answer
        cannot be read."""
        status, body = self.ask(self.api("jeuInfos.php", {"output": "json", **which}), 32 << 20)
        if status != 200:
            return {}
        try:
            game = json.loads(body)["response"]["jeu"]
            return game if game["id"] else {}
        except (ValueError, KeyError, TypeError):
            return None

    def game_by_number(self, kept: dict) -> dict | None:
        """ScreenScraper's game of a kept one's number (one_game)."""
        game = self.one_game({"systemeid": str(kept["system"]), "gameid": kept["id"]})
        return {} if game and str(game["id"]) != kept["id"] else game

    def look_through(self, path: Path, kept: dict) -> dict:
        """What a kept game has of the kinds there are now: asked for by its
        number, once."""
        game = self.game_by_number(kept)
        if game is None:
            raise TryLater("ScreenScraper's answer is not a game")
        if game:
            kept["media"] = media_of(game)
        kept["types"] = list(KINDS.values())
        write_atomic(path, json.dumps(kept).encode("utf-8"))
        return kept

    def picture(self, system: str, name: str, kind: str) -> bytes | None:
        """The picture, from the folder, from ScreenScraper or, for what it
        has not, from TheGamesDB; None when there is none. Raises TryLater
        when ScreenScraper cannot say, CannotSay when TheGamesDB cannot."""
        found = self.scraped_picture(system, name, kind)
        if found is None and self.games_key and kind in GAMES_KINDS:
            found = self.games_picture(system, name, kind)
        return found

    # -- TheGamesDB --------------------------------------------------------

    def games_ask(self, what: str, url: str, limit: int) -> bytes | None:
        """A page of TheGamesDB's (what: "search" or "picture"). Raises
        CannotSay when it does not answer, and then for an hour without asking
        it. None once its month's allowance is spent, until there is a new
        one: most of a month goes by like that, and a player told "ask again"
        would ask at every start. Nothing is kept as missing either way."""
        if self.clock() < self.games_rest[what]:
            if what == "search" and self.games_spent:
                return None
            raise CannotSay
        with self.turn():  # no turn is this server's doing, not TheGamesDB's: TryLater, no rest
            self.games_asked += 1
            try:
                status, body = self.get(url, limit)
            except TryLater:
                status, body = 599, b""
        if status == 200 and len(body) <= limit:
            return body
        rest = GAMES_REST
        self.games_spent = False
        try:
            answer = json.loads(body)
            left, timer = answer["remaining_monthly_allowance"], answer["allowance_refresh_timer"]
            if left == 0 and isinstance(timer, int) and what == "search":
                self.games_left = 0
                self.games_spent = True
                rest = min(max(timer, GAMES_REST), GAMES_MONTH)
        except (ValueError, KeyError, TypeError):
            pass  # it says no more than that it does not answer
        self.games_rest[what] = self.clock() + rest
        if self.games_spent:
            return None
        raise CannotSay

    def games_find(self, system: str, name: str) -> dict | None:
        """TheGamesDB's game of that name with the pictures of its box
        ({"id", "name", "art": {kind: address}}), or None. Kept, found or
        not; not kept when it could not say."""
        number = GAMES_SYSTEMS.get(system)
        wanted = plain(name)
        if number is None or not wanted:
            return None
        key = hashlib.sha256(("%d\n%s" % (number, wanted)).encode("utf-8")).hexdigest()
        path = self.cache / "games" / ("t" + key + ".json")
        try:
            kept = json.loads(path.read_text(encoding="utf-8"))
            if kept.get("id") or self.clock() - kept.get("at", 0) < NOT_FOUND_FOR:
                return kept if kept.get("id") else None
        except (OSError, ValueError):
            pass
        query = {
            "apikey": self.games_key,
            "name": search_words(name),
            "filter[platform]": str(number),
            "include": "boxart",
        }
        address = GAMES_API + "Games/ByGameName?" + urllib.parse.urlencode(query)
        body = self.games_ask("search", address, 8 << 20)
        if body is None:
            return None
        try:
            answer = json.loads(body)
            games = answer["data"]["games"] or []
            boxes = (answer.get("include") or {}).get("boxart") or {}
        except (ValueError, KeyError, TypeError) as error:
            self.games_rest["search"] = self.clock() + GAMES_REST
            self.games_spent = False
            raise CannotSay from error
        left = answer.get("remaining_monthly_allowance")
        if isinstance(left, int):
            self.games_left = left
        base = boxes.get("base_url") or {}
        root = str(base.get("large") or base.get("original") or "")
        art_of: dict[str, dict[str, str]] = {}
        for game_id, pictures in (boxes.get("data") or {}).items():
            for picture in pictures or []:
                side = picture.get("side")
                if picture.get("type") == "boxart" and side in GAMES_KINDS.values() and root:
                    kind = next(k for k, v in GAMES_KINDS.items() if v == side)
                    art_of.setdefault(str(game_id), {}).setdefault(kind, root + str(picture.get("filename", "")))
        named = [
            ([str(game.get("game_title", ""))], "back" in art_of.get(str(game.get("id")), {}), game)
            for game in games
            if isinstance(game, dict) and game.get("id")
        ]
        game = nearest(named, wanted)
        record = {"at": self.clock(), "system": "t%d" % number, "v": SEARCH}
        if game is not None:
            record["id"] = str(game["id"])
            record["name"] = str(game.get("game_title", ""))
            record["asked"] = system
            record["art"] = art_of.get(str(game["id"]), {})
        write_atomic(path, json.dumps(record).encode("utf-8"))
        return record if record.get("id") else None

    def games_picture(self, system: str, name: str, kind: str) -> bytes | None:
        """TheGamesDB's picture of the game's box (a JPEG), or None."""
        game = self.games_find(system, name)
        address = (game or {}).get("art", {}).get(kind)
        if not address or not address.startswith("https://"):
            return None
        stem = re.sub(r"[^A-Za-z0-9-]", "_", "%s-%s-%s-tgdb" % (game["system"], game["id"], KINDS[kind]))
        path = self.cache / "pictures" / (stem + ".jpg")
        none = self.cache / "pictures" / (stem + ".none")
        try:
            return path.read_bytes()
        except OSError:
            pass
        try:
            if self.clock() - none.stat().st_mtime < NOT_FOUND_FOR:
                return None
        except OSError:
            pass
        body = self.games_ask("picture", address, MAX_PICTURE)
        if not body.startswith(b"\xff\xd8\xff"):
            write_atomic(none, b"")
            return None
        write_atomic(path, body)
        self.listed = None
        self.counted = None
        return body

    # -- ScreenScraper's pictures ------------------------------------------

    def scraped_picture(self, system: str, name: str, kind: str) -> bytes | None:
        """The picture, from the folder or from ScreenScraper; None when
        there is none. Raises TryLater when ScreenScraper cannot say."""
        media = KINDS.get(kind)
        game = self.find_game(system, name, media) if media else None
        if game is None:
            return None
        places = [place for kind_, place in game.get("media", []) if kind_ == media]
        # The best first, then the others there are: ScreenScraper lists a
        # back for games it has no scan of, and sends a blank green sheet for
        # it (is_blank).
        for region, disc in in_order(places, name):
            stem = "%s-%s-%s-%s" % (game["system"], game["id"], media, region or "none")
            stem = re.sub(r"[^A-Za-z0-9-]", "_", stem + ("_" + disc if disc else ""))
            path = self.cache / "pictures" / (stem + ".png")
            none = self.cache / "pictures" / (stem + ".none")
            try:
                body = path.read_bytes()
                if not is_blank(body):
                    return body
                # Kept before blanks were known for what they are.
                write_atomic(none, b"")
                path.unlink()
                self.listed = None
                self.counted = None
                continue
            except OSError:
                pass
            try:
                if self.clock() - none.stat().st_mtime < NOT_FOUND_FOR:
                    continue
            except OSError:
                pass
            status, body = self.ask(
                self.api(
                    "mediaJeu.php",
                    {
                        "systemeid": str(game["system"]),
                        "jeuid": game["id"],
                        "media": media + ("(%s)" % region if region else "")
                                 + ("[%s]" % disc if disc else ""),
                        "maxheight": str(HEIGHTS.get(media, HEIGHT)),
                        "outputformat": "png",
                    },
                ),
                MAX_PICTURE,
            )
            if status != 200 or not body.startswith(b"\x89PNG") or is_blank(body):
                write_atomic(none, b"")
                continue
            write_atomic(path, body)
            self.counted = None
            return body
        return None

    def drop_blanks(self) -> int:
        """Forgets the blank sheets kept before they were known for what
        they are (is_blank). How many."""
        dropped = 0
        for path in list((self.cache / "pictures").glob("*.png")):
            try:
                if path.stat().st_size > 16384 or not is_blank(path.read_bytes()):
                    continue
                write_atomic(path.with_suffix(".none"), b"")
                path.unlink()
                dropped += 1
            except OSError:
                continue
        self.counted = None
        return dropped

    def pictures_kept(self) -> int:
        """How many pictures are kept, for the health page. Counted when a
        picture came or went, else at most every half minute: the page is
        asked for by whatever watches the server, as often as it likes and by
        anyone, and the folder holds tens of thousands of files (it was read
        through twice for every such request)."""
        counted = self.counted
        if counted is not None and 0 <= self.clock() - counted[0] < HEALTH_FOR:
            return counted[1]
        pictures = 0
        try:
            with os.scandir(self.cache / "pictures") as entries:
                for entry in entries:
                    if entry.name.endswith((".png", ".jpg")):
                        pictures += 1
        except OSError:
            pass  # a folder that cannot be read holds nothing to serve
        self.counted = (self.clock(), pictures)
        return pictures

    # -- The browser -------------------------------------------------------

    def name_kept(self) -> int:
        """Asks ScreenScraper what the games kept before names were (by an
        older server) are called: one request each, once. How many it named."""
        named = 0
        for path in sorted((self.cache / "games").glob("*.json")):
            try:
                kept = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if not kept.get("id") or kept.get("name"):
                continue
            game = self.game_by_number(kept)
            if not game:
                continue
            kept["name"] = game_name(game)
            write_atomic(path, json.dumps(kept).encode("utf-8"))
            named += 1
        self.listed = None
        return named

    def listing(self) -> bytes:
        """What is kept, for the browser (JSON): totals, systems, and each
        game with its pictures. Counted at most every half minute."""
        if self.listed is not None and self.clock() - self.listed[0] < BROWSE_FOR:
            return self.listed[1]
        by_number = {number: key for key, (number, _) in reversed(list(SYSTEMS.items()))}
        known: dict[tuple[str, str], dict] = {}
        for path in (self.cache / "games").glob("*.json"):
            try:
                kept = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if kept.get("id"):
                known[(str(kept.get("system")), re.sub(r"[^A-Za-z0-9-]", "_", kept["id"]))] = kept
        kinds = {media: kind for kind, media in KINDS.items()}
        games: dict[tuple[str, str], dict] = {}
        pictures = size = missing = 0
        for entry in os.scandir(self.cache / "pictures"):
            if entry.name.endswith(".none"):
                missing += 1
                continue
            match = PICTURE_NAME.match(entry.name)
            if match is None:
                continue
            number, game_id, media, region = match.groups()
            pictures += 1
            size += entry.stat().st_size
            kept = known.get((number, game_id), {})
            game = games.setdefault(
                (number, game_id),
                {
                    "system": kept.get("asked")
                    or (by_number.get(int(number)) if number.isdigit() else None)
                    or "System %s" % number,
                    "id": game_id,
                    "name": kept.get("name") or "Game %s" % game_id,
                    "pictures": [],
                },
            )
            game["pictures"].append(
                {"kind": kinds[media], "region": region.replace("_", " "), "file": entry.name})
        ordered = sorted(games.values(), key=lambda game: (plain(game["name"]), game["system"]))
        counts: dict[str, int] = {}
        for game in ordered:
            counts[game["system"]] = counts.get(game["system"], 0) + 1
        disk = shutil.disk_usage(self.cache)
        body = json.dumps(
            {
                "kept": {
                    "games": len(ordered),
                    "pictures": pictures,
                    "missing": missing,
                    "bytes": size,
                    "disk_total": disk.total,
                    "disk_free": disk.free,
                    "asked": self.asked,
                },
                "systems": [{"key": key, "games": counts[key]} for key in sorted(counts)],
                "games": ordered,
            }
        ).encode("utf-8")
        self.listed = (self.clock(), body)
        return body

    def health(self) -> str:
        """What the health page says."""
        words = "ok\npictures kept: %d\nasked ScreenScraper: %d\n" % (self.pictures_kept(), self.asked)
        if self.games_key:
            words += "asked TheGamesDB: %d\n" % self.games_asked
            if self.games_left is not None:
                words += "TheGamesDB allowance left: %d\n" % self.games_left
            until = self.games_rest["search"]
            if self.clock() < until:
                words += "TheGamesDB is not asked before %s UTC\n" % time.strftime(
                    "%Y-%m-%d %H:%M", time.gmtime(until))
        return words

    def kept_picture(self, name: str) -> bytes | None:
        """A kept picture by its file name, for the browser."""
        if PICTURE_NAME.match(name) is None:
            return None
        try:
            return (self.cache / "pictures" / name).read_bytes()
        except OSError:
            return None


def pick_game(body: bytes, wanted: str) -> dict | None:
    """Of a search's answers, the game of that name; else the first, which
    ScreenScraper thinks the likeliest, when its name holds every word."""
    try:
        games = json.loads(body)["response"]["jeux"]
    except (ValueError, KeyError, TypeError):
        return None
    games = [game for game in games if isinstance(game, dict) and game.get("id")]
    return nearest(
        [
            (
                [str(n.get("text", "")) for n in game.get("noms", []) if isinstance(n, dict)],
                any(m.get("type") == KINDS["back"] for m in game.get("medias", [])),
                game,
            )
            for game in games
        ],
        wanted,
    )


def nearest(named: list[tuple[list[str], bool, dict]], wanted: str) -> dict | None:
    """Of a search's answers (each: its names, whether it has a back, the
    game), the one asked for (wanted: plain()); None when none is it."""
    for names, _, game in named:
        if wanted in [plain(name) for name in names]:
            return game
    # No game of that very name: one whose name holds every word asked for
    # ("Horizon II: Forbidden West" for "Horizon Forbidden West"), or whose
    # every word was asked for ("UFC 5" for "EA Sports UFC 5"), the numbers
    # in both the same, so that a sequel is never taken for its forebear.
    # Of several, one that has a back, then the name nearest in length.
    words = set(wanted.split())
    numbers = {word for word in words if word.isdigit()}
    best = None
    for names, has_back, game in named:
        for name in names:
            theirs = set(plain(name).split())
            if not theirs or {word for word in theirs if word.isdigit()} != numbers:
                continue
            if words <= theirs or (len(theirs) >= 2 and theirs <= words):
                score = (not has_back, len(words ^ theirs))
                if best is None or score < best[0]:
                    best = (score, game)
    return best[1] if best else None


def is_blank(png: bytes) -> bool:
    """A PNG of one flat colour: what ScreenScraper sends for a back it has
    no scan of (a green sheet of a few kilobytes). A scan is never so small,
    so only small files are looked into."""
    if len(png) > 16384 or not png.startswith(b"\x89PNG\r\n\x1a\n"):
        return False
    pos, packed = 8, b""
    while pos + 8 <= len(png):
        size = int.from_bytes(png[pos:pos + 4], "big")
        if png[pos + 4:pos + 8] == b"IDAT":
            packed += png[pos + 8:pos + 8 + size]
        pos += 12 + size
    try:
        return len(set(zlib.decompress(packed))) <= 8
    except zlib.error:
        return False


def game_name(game: dict) -> str:
    """What a game of ScreenScraper's is called: its American or world
    name before the others."""
    names = [n for n in game.get("noms", []) if isinstance(n, dict) and n.get("text")]
    for region in ("us", "wor", "eu", "ss"):
        for entry in names:
            if entry.get("region") == region:
                return str(entry["text"])
    return str(names[0]["text"]) if names else ""


def picture_type(picture: bytes) -> str:
    """ScreenScraper's are PNG, TheGamesDB's JPEG."""
    return "image/jpeg" if picture.startswith(b"\xff\xd8\xff") else "image/png"


def write_atomic(path: Path, data: bytes) -> None:
    scratch = path.with_name(path.name + ".part%d" % threading.get_ident())
    scratch.write_bytes(data)
    os.replace(scratch, path)


class Listener(ThreadingHTTPServer):
    """The web server, with nothing to say of a player who hung up."""

    def handle_error(self, request, client_address):
        if not isinstance(sys.exc_info()[1], ConnectionError):
            super().handle_error(request, client_address)


def make_handler(server: ArtServer, limiter: Limiter, trust_proxy: bool, browse: bool = False):
    page = b""
    if browse:
        page = Path(__file__).with_name("browse.html").read_bytes()

    class Handler(BaseHTTPRequestHandler):
        server_version = "orion-art"
        protocol_version = "HTTP/1.1"

        def log_message(self, *_):  # names of games are nobody's business
            return

        def say(self, status: int, body: bytes, kind: str = "text/plain; charset=utf-8"):
            self.send_response(status)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            if status == 200 and kind.startswith("image/"):
                self.send_header("Cache-Control", "public, max-age=2592000")
            self.end_headers()
            self.wfile.write(body)

        def who(self) -> str:
            forwarded = self.headers.get("X-Forwarded-For", "") if trust_proxy else ""
            return forwarded.split(",")[-1].strip() or self.client_address[0]

        def do_GET(self):  # noqa: N802 (the name http.server asks for)
            url = urllib.parse.urlsplit(self.path)
            if url.path == "/v1/health":
                self.say(200, server.health().encode("utf-8"))
                return
            if browse and url.path.startswith("/browse"):
                self.browse(url.path[len("/browse"):])
                return
            if url.path != "/v1/cover":
                self.say(404, b"no such page\n")
                return
            query = urllib.parse.parse_qs(url.query)
            system = query.get("system", [""])[0]
            name = query.get("name", [""])[0]
            kind = query.get("kind", ["back"])[0]
            if system not in SYSTEMS or kind not in KINDS or not name or len(name) > MAX_NAME:
                self.say(400, b"system, name and kind are needed\n")
                return
            if not limiter.allow(self.who()):
                self.say(429, b"asked too often; try again in an hour\n")
                return
            try:
                picture = server.picture(system, name, kind)
            except TryLater as why:
                self.say(503, ("try later: %s\n" % why).encode("utf-8"))
                return
            except CannotSay:
                # An ORION that does not ask for more than a yes or a no
                # takes anything but a 404 for trouble of the server's.
                if query.get("sure", [""])[0] == "1":
                    self.say(424, b"a source did not answer\n")
                    return
                picture = None
            if picture is None:
                self.say(404, b"none\n")
            else:
                self.say(200, picture, picture_type(picture))

        def browse(self, path: str):
            """The pages of the browser: only what is kept, nothing asked
            of ScreenScraper."""
            if path == "":
                self.send_response(301)
                self.send_header("Location", "/browse/")
                self.send_header("Content-Length", "0")
                self.end_headers()
            elif path == "/":
                self.say(200, page, "text/html; charset=utf-8")
            elif path == "/list.json":
                self.say(200, server.listing(), "application/json")
            elif path.startswith("/picture/"):
                picture = server.kept_picture(path[len("/picture/"):])
                if picture is None:
                    self.say(404, b"none\n")
                else:
                    self.say(200, picture, picture_type(picture))
            else:
                self.say(404, b"no such page\n")

    return Handler


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--cache", default="./art-cache", help="the folder pictures are kept in")
    parser.add_argument("--host", default="127.0.0.1", help="the address to listen on")
    parser.add_argument("--port", type=int, default=8787)
    parser.add_argument("--per-hour", type=int, default=1500,
                        help="requests one address may make in an hour")
    parser.add_argument("--trust-proxy", action="store_true",
                        help="take the asker's address from X-Forwarded-For (behind a web server)")
    parser.add_argument("--browse", action="store_true",
                        help="serve /browse/, a page to look through what is kept")
    parser.add_argument("--name-kept", action="store_true",
                        help="ask what the games kept without a name are called, then stop")
    options = parser.parse_args()
    login = {
        "devid": os.environ.get("SCREENSCRAPER_DEVID", ""),
        "devpassword": os.environ.get("SCREENSCRAPER_DEVPASSWORD", ""),
    }
    # A member's own login raises what ScreenScraper allows; optional.
    if os.environ.get("SCREENSCRAPER_USER"):
        login["ssid"] = os.environ["SCREENSCRAPER_USER"]
        login["sspassword"] = os.environ.get("SCREENSCRAPER_PASSWORD", "")
    if not login["devid"]:
        print("SCREENSCRAPER_DEVID is not set: only what is already kept will be served")
    art = ArtServer(Path(options.cache), login, games_key=os.environ.get("THEGAMESDB_KEY", ""))
    blanks = art.drop_blanks()
    if blanks:
        print("forgot %d blank sheets" % blanks)
    if options.name_kept:
        print("named %d games" % art.name_kept())
        return
    handler = make_handler(art, Limiter(options.per_hour), options.trust_proxy, options.browse)
    with Listener((options.host, options.port), handler) as httpd:
        print("listening on %s:%d, keeping pictures in %s" % (options.host, options.port, options.cache))
        httpd.serve_forever()


if __name__ == "__main__":
    main()
