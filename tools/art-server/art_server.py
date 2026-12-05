#!/usr/bin/env python3
# ORION Media Center - The art server: case backs and spines from ScreenScraper, kept once fetched.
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

Put it behind a web server that speaks HTTPS (docs/platform/ART_SERVER.md).

    GET /v1/cover?system=<system>&name=<game>&kind=back|side|front|texture
        200 the picture (PNG), 404 none, 429 asked too often, 503 try later
    GET /v1/health
        200 "ok" and what is kept
    GET /browse/            (only with --browse)
        a page to look through what is kept: browse.html, beside this file

Needs Python 3.9 or newer, nothing else.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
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
}

# ScreenScraper's numbers for the systems, by the name ORION knows them by
# (the libretro database's; "ps4" and "ps5" are the console's own games).
# The names beside them find the number again in ScreenScraper's own list
# when it can be read, so a number that changed there is not trusted here.
SYSTEMS = {
    "ps4": (60, ["Playstation 4"]),
    "ps5": (284, ["Playstation 5"]),
    "Sony - PlayStation": (57, ["Playstation"]),
    "Sony - PlayStation 2": (58, ["Playstation 2"]),
    "Sony - PlayStation Portable": (61, ["PSP"]),
    "Sony - PlayStation Vita": (62, ["PS Vita"]),
    "Nintendo - Nintendo Entertainment System": (3, ["NES"]),
    "Nintendo - Super Nintendo Entertainment System": (4, ["Super Nintendo"]),
    "Nintendo - Nintendo 64": (14, ["Nintendo 64"]),
    "Nintendo - GameCube": (13, ["GameCube"]),
    "Nintendo - Wii": (16, ["Wii"]),
    "Nintendo - Wii U": (18, ["Wii U"]),
    "Nintendo - Switch": (225, ["Switch"]),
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
    "Microsoft - Xbox": (32, ["Xbox"]),
    "Microsoft - Xbox 360": (33, ["Xbox 360"]),
    "NEC - PC Engine - TurboGrafx 16": (31, ["PC Engine"]),
    "SNK - Neo Geo Pocket Color": (82, ["Neo-Geo Pocket Color"]),
    "Atari - 2600": (26, ["Atari 2600"]),
    "Atari - Lynx": (28, ["Lynx"]),
}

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
# A kept picture's file name: system, game, ScreenScraper's kind, region.
PICTURE_NAME = re.compile(r"^(\d+)-([A-Za-z0-9_]+)-(box-2D-back|box-2D-side|box-2D|box-texture)-(\w+)\.png$")
MAX_PICTURE = 8 << 20
MAX_NAME = 200


class TryLater(Exception):
    """ScreenScraper is closed, busy, or refused the login: nothing to keep."""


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


def http_get(url: str, limit: int) -> tuple[int, bytes]:
    """A page's status and body; ScreenScraper's refusals come back as statuses."""
    request = urllib.request.Request(url, headers={"User-Agent": SOFTWARE})
    try:
        with urllib.request.urlopen(request, timeout=40) as answer:
            return answer.status, answer.read(limit + 1)
    except urllib.error.HTTPError as error:
        return error.code, error.read(4096)
    except (urllib.error.URLError, OSError) as error:
        raise TryLater(str(error)) from error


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

    def __init__(self, cache: Path, login: dict[str, str], get=http_get, clock=time.time):
        self.cache = cache
        self.login = login
        self.get = get
        self.clock = clock
        self.pause = time.sleep
        # One request to ScreenScraper at a time: a login has few threads.
        self.upstream = threading.Lock()
        self.system_ids: dict[str, int] | None = None
        self.asked = 0
        self.listed: tuple[float, bytes] | None = None  # the browser's list, and when
        (cache / "games").mkdir(parents=True, exist_ok=True)
        (cache / "pictures").mkdir(parents=True, exist_ok=True)

    # -- ScreenScraper -----------------------------------------------------

    def api(self, page: str, fields: dict[str, str]) -> str:
        query = {"softname": SOFTWARE, **self.login, **fields}
        return API + page + "?" + urllib.parse.urlencode(query)

    def ask(self, url: str, limit: int) -> tuple[int, bytes]:
        if not self.login.get("devid"):
            raise TryLater("no ScreenScraper login is set")
        with self.upstream:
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

    def find_game(self, system: str, name: str) -> dict | None:
        """The game's number and its pictures (kind, region), or None when
        ScreenScraper has no such game. Kept, found or not."""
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
            if kept.get("id") or fresh:
                return kept if kept.get("id") else None
        except (OSError, ValueError):
            pass
        game = None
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
                break
        record = {"at": self.clock(), "system": number, "v": SEARCH}
        if game is not None:
            record["id"] = str(game.get("id", ""))
            # For the browser: what the game is called, and the system as
            # ORION named it.
            record["name"] = game_name(game)
            record["asked"] = system
            record["media"] = [
                [str(m.get("type", "")), str(m.get("region", ""))]
                for m in game.get("medias", [])
                if m.get("type") in KINDS.values()
            ]
        write_atomic(path, json.dumps(record).encode("utf-8"))
        return record if record.get("id") else None

    def picture(self, system: str, name: str, kind: str) -> bytes | None:
        """The picture, from the folder or from ScreenScraper; None when
        there is none. Raises TryLater when ScreenScraper cannot say."""
        media = KINDS.get(kind)
        game = self.find_game(system, name) if media else None
        if game is None:
            return None
        regions = [region for kind_, region in game.get("media", []) if kind_ == media]
        if not regions:
            return None
        # The game's own region first, then the others it has the picture
        # in: ScreenScraper lists a back for games it has no scan of, and
        # sends a blank green sheet for it (is_blank).
        ordered = [r for r in regions_for(name) if r in regions]
        ordered += [r for r in regions if r not in ordered]
        for region in ordered:
            stem = "%s-%s-%s-%s" % (game["system"], game["id"], media, region or "none")
            stem = re.sub(r"[^A-Za-z0-9-]", "_", stem)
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
                        "media": "%s(%s)" % (media, region) if region else media,
                        "maxheight": "1024",
                        "outputformat": "png",
                    },
                ),
                MAX_PICTURE,
            )
            if status != 200 or not body.startswith(b"\x89PNG") or is_blank(body):
                write_atomic(none, b"")
                continue
            write_atomic(path, body)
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
        return dropped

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
            status, body = self.ask(
                self.api(
                    "jeuInfos.php",
                    {"output": "json", "systemeid": str(kept["system"]), "gameid": kept["id"]},
                ),
                32 << 20,
            )
            try:
                game = json.loads(body)["response"]["jeu"] if status == 200 else {}
            except (ValueError, KeyError, TypeError):
                game = {}
            if str(game.get("id", "")) != kept["id"]:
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
                known[(str(kept.get("system")), kept["id"])] = kept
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
                    "system": kept.get("asked") or by_number.get(int(number), "System %s" % number),
                    "id": game_id,
                    "name": kept.get("name") or "Game %s" % game_id,
                    "pictures": [],
                },
            )
            game["pictures"].append({"kind": kinds[media], "region": region, "file": entry.name})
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
    for game in games:
        names = [plain(str(n.get("text", ""))) for n in game.get("noms", [])]
        if wanted in names:
            return game
    # No game of that very name: one whose name holds every word asked for
    # ("Horizon II: Forbidden West" for "Horizon Forbidden West"), or whose
    # every word was asked for ("UFC 5" for "EA Sports UFC 5"), the numbers
    # in both the same, so that a sequel is never taken for its forebear.
    # Of several, one that has a back, then the name nearest in length.
    words = set(wanted.split())
    numbers = {word for word in words if word.isdigit()}
    best = None
    for game in games:
        has_back = any(m.get("type") == KINDS["back"] for m in game.get("medias", []))
        for entry in game.get("noms", []):
            theirs = set(plain(str(entry.get("text", ""))).split())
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


def write_atomic(path: Path, data: bytes) -> None:
    scratch = path.with_name(path.name + ".part%d" % threading.get_ident())
    scratch.write_bytes(data)
    os.replace(scratch, path)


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
            if status == 200 and kind == "image/png":
                self.send_header("Cache-Control", "public, max-age=2592000")
            self.end_headers()
            self.wfile.write(body)

        def who(self) -> str:
            forwarded = self.headers.get("X-Forwarded-For", "") if trust_proxy else ""
            return forwarded.split(",")[-1].strip() or self.client_address[0]

        def do_GET(self):  # noqa: N802 (the name http.server asks for)
            url = urllib.parse.urlsplit(self.path)
            if url.path == "/v1/health":
                pictures = sum(1 for _ in (server.cache / "pictures").glob("*.png"))
                self.say(200, ("ok\npictures kept: %d\nasked ScreenScraper: %d\n"
                               % (pictures, server.asked)).encode("utf-8"))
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
            if picture is None:
                self.say(404, b"none\n")
            else:
                self.say(200, picture, "image/png")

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
                    self.say(200, picture, "image/png")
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
    art = ArtServer(Path(options.cache), login)
    blanks = art.drop_blanks()
    if blanks:
        print("forgot %d blank sheets" % blanks)
    if options.name_kept:
        print("named %d games" % art.name_kept())
        return
    handler = make_handler(art, Limiter(options.per_hour), options.trust_proxy, options.browse)
    with ThreadingHTTPServer((options.host, options.port), handler) as httpd:
        print("listening on %s:%d, keeping pictures in %s" % (options.host, options.port, options.cache))
        httpd.serve_forever()


if __name__ == "__main__":
    main()
