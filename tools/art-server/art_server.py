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

Needs Python 3.9 or newer, nothing else.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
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
MAX_PICTURE = 8 << 20
MAX_NAME = 200


class TryLater(Exception):
    """ScreenScraper is closed, busy, or refused the login: nothing to keep."""


def plain(text: str) -> str:
    """A name as it is compared: no accents, case, tags or punctuation."""
    text = unicodedata.normalize("NFKD", text)
    text = "".join(c for c in text if not unicodedata.combining(c)).lower()
    text = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", text)
    text = re.sub(r"\.[a-z0-9]{2,4}$", "", text.strip())
    text = text.replace("&", " and ")
    return " ".join(re.findall(r"[a-z0-9]+", text))


def search_words(name: str) -> str:
    """What is typed into ScreenScraper's search: the name without its tags."""
    text = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", name)
    text = re.sub(r"\.[A-Za-z0-9]{2,4}$", "", text.strip())
    return " ".join(text.split())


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
        # One request to ScreenScraper at a time: a login has few threads.
        self.upstream = threading.Lock()
        self.system_ids: dict[str, int] | None = None
        self.asked = 0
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
            self.asked += 1
            status, body = self.get(url, limit)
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
            if kept.get("id") or self.clock() - kept.get("at", 0) < NOT_FOUND_FOR:
                return kept if kept.get("id") else None
        except (OSError, ValueError):
            pass
        status, body = self.ask(
            self.api(
                "jeuRecherche.php",
                {"output": "json", "systemeid": str(number), "recherche": search_words(name)},
            ),
            32 << 20,
        )
        game = pick_game(body, wanted) if status == 200 else None
        record = {"at": self.clock(), "system": number}
        if game is not None:
            record["id"] = str(game.get("id", ""))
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
        region = next((r for r in regions_for(name) if r in regions), regions[0])
        stem = "%s-%s-%s-%s" % (game["system"], game["id"], media, region or "none")
        stem = re.sub(r"[^A-Za-z0-9-]", "_", stem)
        path = self.cache / "pictures" / (stem + ".png")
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
        if status != 200 or not body.startswith(b"\x89PNG"):
            write_atomic(none, b"")
            return None
        write_atomic(path, body)
        return body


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
    words = set(wanted.split())
    for game in games:
        for entry in game.get("noms", []):
            if words <= set(plain(str(entry.get("text", ""))).split()):
                return game
    return None


def write_atomic(path: Path, data: bytes) -> None:
    scratch = path.with_name(path.name + ".part%d" % threading.get_ident())
    scratch.write_bytes(data)
    os.replace(scratch, path)


def make_handler(server: ArtServer, limiter: Limiter, trust_proxy: bool):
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
    handler = make_handler(art, Limiter(options.per_hour), options.trust_proxy)
    with ThreadingHTTPServer((options.host, options.port), handler) as httpd:
        print("listening on %s:%d, keeping pictures in %s" % (options.host, options.port, options.cache))
        httpd.serve_forever()


if __name__ == "__main__":
    main()
