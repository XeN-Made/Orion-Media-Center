# ORION Media Center - Tests: the art server keeps what ScreenScraper answers and asks once.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# ScreenScraper is played by a function: no network. The games are invented.

import importlib.util
import json
import os
import re
import socket
import tempfile
import threading
import time
import unittest
import unittest.mock
import urllib.error
import urllib.parse
import urllib.request
import zlib
from http.server import ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location(
    "art_server", ROOT / "tools" / "art-server" / "art_server.py"
)
art_server = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(art_server)

PNG = b"\x89PNG\r\n\x1a\n" + b"picture"
JPEG = b"\xff\xd8\xff" + b"picture"


def flat_png(width=40, height=60, colour=b"\x00\xff\x00\xff"):
    """A real PNG of one colour: the green sheet ScreenScraper sends for a
    back it has no scan of."""

    def chunk(tag, data):
        body = tag + data
        return len(data).to_bytes(4, "big") + body + zlib.crc32(body).to_bytes(4, "big")

    header = width.to_bytes(4, "big") + height.to_bytes(4, "big") + bytes([8, 6, 0, 0, 0])
    rows = (b"\x00" + colour * width) * height
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
LOGIN = {"devid": "dev", "devpassword": "secret"}


class Upstream:
    """ScreenScraper, for the tests: one PSP game with a US back and a
    European side, and whatever status it is told to answer with."""

    def __init__(self):
        self.calls = []
        self.status = 200
        self.blank = set()  # the pictures ("box-2D-back(us)") it sends a green sheet for
        self.spelled = {}  # searches it answers, by the very words: its own spelling of names
        self.games = {"code": 200, "data": {"games": []}}  # what TheGamesDB answers a search
        self.games_status = 200
        self.games_pictures = 200  # what its pictures' server answers
        self.by_number = {}  # games as it answers for them by their number
        self.by_file = {}  # and by a system and the name of a file

    def __call__(self, url, limit):
        parts = urllib.parse.urlsplit(url)
        query = {k: v[0] for k, v in urllib.parse.parse_qs(parts.query).items()}
        page = parts.path.rsplit("/", 1)[-1]
        self.calls.append((page, query))
        if parts.netloc == "api.thegamesdb.net":
            return self.games_status, json.dumps(self.games).encode()
        if parts.netloc == "cdn.thegamesdb.example":
            return self.games_pictures, JPEG + page.encode()
        if self.status != 200:
            return self.status, b""
        if page == "systemesListe.php":
            systems = [{"id": 61, "noms": {"nom_eu": "PSP", "noms_commun": "PSP,Playstation Portable"}}]
            return 200, json.dumps({"response": {"systemes": systems}}).encode()
        if page == "jeuRecherche.php":
            if query["recherche"] in self.spelled:
                return 200, json.dumps({"response": {"jeux": self.spelled[query["recherche"]]}}).encode()
            if "quiet" not in query["recherche"].lower():
                return 200, json.dumps({"response": {"jeux": [{}]}}).encode()  # as it answers a miss
            games = [
                {
                    "id": "7001",
                    "noms": [{"region": "us", "text": "Quiet Bay 2"}],
                    "medias": [{"type": "box-2D-back", "region": "us"}],
                },
                {
                    "id": "7000",
                    "noms": [{"region": "wor", "text": "Quiet Bay"}],
                    "medias": [
                        {"type": "box-2D-back", "region": "us"},
                        {"type": "box-2D-back", "region": "eu"},
                        {"type": "box-2D-side", "region": "eu"},
                        {"type": "fanart", "region": "wor"},
                    ],
                },
            ]
            return 200, json.dumps({"response": {"jeux": games}}).encode()
        if page == "jeuInfos.php":
            game = (self.by_number.get(query["gameid"]) if "gameid" in query
                    else self.by_file.get((query["systemeid"], query["romnom"])))
            return (404, b"") if game is None else (200, game)
        if page == "mediaJeu.php":
            if query["media"] in self.blank:
                return 200, flat_png()
            return 200, PNG + query["media"].encode()
        return 404, b""


class ArtServerTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.upstream = Upstream()
        self.now = [1000.0]
        self.art = art_server.ArtServer(
            Path(self.folder.name), dict(LOGIN), self.upstream, lambda: self.now[0]
        )
        self.art.pause = lambda seconds: None

    def tearDown(self):
        self.folder.cleanup()

    def pages(self):
        return [page for page, _ in self.upstream.calls]

    def test_names_are_compared_without_tags_and_accents(self):
        self.assertEqual(art_server.plain("Quiet Bay (USA) (En,Fr).iso"), "quiet bay")
        self.assertEqual(art_server.plain("Pokémon: Café & Bar [!]"), "pokemon cafe and bar")
        self.assertEqual(art_server.search_words("Quiet Bay (USA) [b].cso"), "Quiet Bay")
        self.assertEqual(art_server.regions_for("Quiet Bay (Europe)")[0], "eu")
        self.assertEqual(art_server.regions_for("Quiet Bay")[0], "wor")

    def test_a_picture_is_fetched_once_then_served_from_the_folder(self):
        system = "Sony - PlayStation Portable"
        first = self.art.picture(system, "Quiet Bay (Europe).iso", "back")
        # The game of that very name, not the sequel listed first; its
        # European back, as the file name says.
        self.assertEqual(first, PNG + b"box-2D-back(eu)")
        self.assertEqual(self.pages(), ["systemesListe.php", "jeuRecherche.php", "mediaJeu.php"])
        search = self.upstream.calls[1][1]
        self.assertEqual(search["systemeid"], "61")
        self.assertEqual(search["recherche"], "Quiet Bay")
        self.assertEqual(search["devid"], "dev")
        media = self.upstream.calls[2][1]
        self.assertEqual((media["jeuid"], media["maxheight"]), ("7000", "1024"))
        # Again, and by another server started on the same folder: nothing asked.
        self.assertEqual(self.art.picture(system, "Quiet Bay (Europe).iso", "back"), first)
        again = art_server.ArtServer(Path(self.folder.name), dict(LOGIN), self.upstream)
        self.assertEqual(again.picture(system, "quiet bay (Europe)", "back"), first)
        self.assertEqual(len(self.upstream.calls), 3)
        # Its side: the game is known, only the picture is asked for. No US
        # side exists, so a US game takes the European one.
        self.assertEqual(self.art.picture(system, "Quiet Bay (USA)", "side"), PNG + b"box-2D-side(eu)")
        self.assertEqual(self.pages()[3:], ["mediaJeu.php"])

    def test_what_it_has_not_is_remembered_for_a_month(self):
        system = "Sony - PlayStation Portable"
        self.assertIsNone(self.art.picture(system, "Moon Garden (USA)", "back"))
        self.assertIsNone(self.art.picture(system, "Moon Garden (USA)", "back"))
        self.assertEqual(self.pages().count("jeuRecherche.php"), 2)  # the name, then a part of it
        # A kind of picture the game has none of asks nothing either.
        self.assertIsNone(self.art.picture(system, "Quiet Bay", "texture"))
        self.assertEqual(self.pages().count("mediaJeu.php"), 0)
        self.now[0] += art_server.NOT_FOUND_FOR + 1
        self.assertIsNone(self.art.picture(system, "Moon Garden (USA)", "back"))
        self.assertEqual(self.pages().count("jeuRecherche.php"), 5)  # Moon Garden again
        # A system ORION has no number for, and a kind it does not know.
        self.assertIsNone(self.art.picture("Vectrex", "Quiet Bay", "back"))
        self.assertIsNone(self.art.picture(system, "Quiet Bay", "poster"))

    def test_a_closed_screenscraper_is_not_remembered(self):
        system = "Sony - PlayStation Portable"
        for status in (401, 403, 423, 429, 430, 500):
            self.upstream.status = status
            with self.assertRaises(art_server.TryLater):
                self.art.picture(system, "Quiet Bay", "back")
        self.upstream.status = 200
        self.assertEqual(self.art.picture(system, "Quiet Bay", "back"), PNG + b"box-2D-back(us)")
        # Without a login nothing is asked at all.
        bare = art_server.ArtServer(Path(self.folder.name) / "bare", {}, self.upstream)
        calls = len(self.upstream.calls)
        with self.assertRaises(art_server.TryLater):
            bare.picture(system, "Moon Garden", "back")
        self.assertEqual(len(self.upstream.calls), calls)

    def test_the_numbers_written_here_stand_in_for_its_list(self):
        # The list cannot be read (it answers 404 to it): PS4 is still 60.
        self.assertEqual(self.art.system_id("ps4"), 60)
        self.assertEqual(self.art.system_id("Sony - PlayStation Portable"), 61)
        self.assertIsNone(self.art.system_id("Vectrex"))

    def test_it_knows_every_system_orion_names(self):
        """A system it does not know gets no backs and no discs: a new one in
        ORION's table needs its line in the server's."""
        source = (ROOT / "src" / "library" / "emulators.cpp").read_text(encoding="utf-8")
        table = source.split("kShortNames[] = {", 1)[1].split("};", 1)[0]
        named = re.findall(r'^\s*\{"([^"]+)"', table, re.M)
        self.assertGreater(len(named), 40)
        self.assertEqual([name for name in named if name not in art_server.SYSTEMS], [])
        self.assertEqual(art_server.ARCADE - set(art_server.SYSTEMS), set())
        # Two with one number are a slip, but for those that are one to it.
        systems = {}
        for name, (number, _) in art_server.SYSTEMS.items():
            systems.setdefault(number, set()).add(name)
        self.assertEqual({number: names for number, names in systems.items() if len(names) > 1}, {
            75: {"FBNeo - Arcade Games", "MAME"},
            104: {"Magnavox - Odyssey2", "Philips - Videopac"},
            15: {"Nintendo - Nintendo DS", "Nintendo - Nintendo DSi"},
        })

    def test_an_arcade_game_is_found_by_its_file(self):
        """Its file has the short name of its set, which is like no title."""
        system = "FBNeo - Arcade Games"
        self.upstream.by_file = {("75", "icomet.zip"): json.dumps({"response": {"jeu": {
            "id": "300", "systeme": {"id": "142", "text": "Some Board"},
            "noms": [{"region": "wor", "text": "Iron Comet : Air Patrol"}],
            "medias": [{"type": "box-2D", "region": "us"}, {"type": "support-2D", "region": "wor"}],
        }}}).encode()}
        self.assertEqual(self.art.picture(system, "icomet.zip", "front"), PNG + b"box-2D(us)")
        self.assertEqual(self.pages(), ["systemesListe.php", "jeuInfos.php", "mediaJeu.php"])
        # Its pictures come under the number of its board, not the one it was
        # asked for under.
        self.assertEqual(self.upstream.calls[-1][1]["systemeid"], "142")
        # Its other pictures, and the same again: nothing more about the game.
        self.assertEqual(self.art.picture(system, "icomet.zip", "media"), PNG + b"support-2D(wor)")
        self.assertIsNone(self.art.picture(system, "icomet.zip", "back"))
        self.assertIsNotNone(self.art.picture(system, "icomet.zip", "front"))
        self.assertEqual(self.pages().count("jeuInfos.php"), 1)
        self.assertEqual(self.pages().count("mediaJeu.php"), 2)
        # The browser has it with the system ORION asked for, by its title.
        listed = json.loads(self.art.listing())
        self.assertEqual([(g["system"], g["name"], len(g["pictures"])) for g in listed["games"]],
                         [(system, "Iron Comet : Air Patrol", 2)])
        # A file it does not know may be a title: searched for, and
        # remembered as missing like any other.
        self.upstream.spelled = {"starfall": [
            {"id": "301", "noms": [{"region": "us", "text": "Starfall"}],
             "medias": [{"type": "box-2D", "region": "us"}]}]}
        self.assertEqual(self.art.picture(system, "starfall.7z", "front"), PNG + b"box-2D(us)")
        self.assertEqual(self.upstream.calls[-1][1]["systemeid"], "75")
        for _ in range(2):
            self.assertIsNone(self.art.picture(system, "nosuch.zip", "front"))
        self.assertEqual(self.pages().count("jeuInfos.php"), 3)
        self.assertEqual(self.pages().count("jeuRecherche.php"), 2)
        # An answer that cannot be read is none, and nothing is kept of it.
        self.upstream.by_file[("75", "comet2.zip")] = b"<html>closed</html>"
        for _ in range(2):
            with self.assertRaises(art_server.TryLater):
                self.art.picture(system, "comet2.zip", "front")
        self.assertEqual(self.pages().count("jeuInfos.php"), 5)
        # A title is searched for, and so is a console's game, whatever the
        # name of its file.
        self.assertIsNotNone(self.art.picture(system, "Quiet Bay (World).zip", "back"))
        self.assertIsNone(self.art.picture("Sony - PlayStation Portable", "icomet.zip", "back"))
        self.assertEqual(self.pages().count("jeuInfos.php"), 5)

    def test_a_game_it_spells_otherwise_is_found_by_a_part_of_its_name(self):
        back = [{"type": "box-2D-back", "region": "us"}]
        self.upstream.spelled = {
            "Forbidden Coast": [
                {"id": "81", "noms": [{"region": "us", "text": "Skyline II: Forbidden Coast - Complete Edition"}]},
                {"id": "80", "noms": [{"region": "us", "text": "Skyline II: Forbidden Coast"}], "medias": back},
            ],
            "Ring 5": [
                {"id": "90", "noms": [{"region": "us", "text": "Ring 5"}], "medias": back},
                {"id": "91", "noms": [{"region": "us", "text": "Ring 4"}], "medias": back},
            ],
            "Ember": [
                {"id": "70", "noms": [{"region": "us", "text": "Ember 2"}], "medias": back},
            ],
        }
        self.assertEqual(
            art_server.search_tries("Skyline Forbidden Coast"),
            ["Skyline Forbidden Coast", "Forbidden Coast", "Skyline"],
        )
        self.assertEqual(art_server.search_words("RING\u2122 5 (USA)"), "RING 5")
        self.assertEqual(art_server.plain("AB Sports\u2122 Ring\u00ae 5"), "ab sports ring 5")
        # Its name holds every word asked for; the one with a back.
        self.assertEqual(self.art.find_game("ps5", "Skyline Forbidden Coast")["id"], "80")
        # Every word of its name was asked for, the number the same.
        self.assertEqual(self.art.find_game("ps5", "AB Sports\u2122 Ring\u00ae 5")["id"], "90")
        # A sequel is not taken for the game asked for.
        self.assertIsNone(self.art.find_game("ps5", "Ember Fall"))
        # A miss kept by an older way of searching is searched for again.
        searches = self.pages().count("jeuRecherche.php")
        for path in (Path(self.folder.name) / "games").glob("*.json"):
            kept = json.loads(path.read_text())
            if not kept.get("id"):
                kept.pop("v")
                path.write_text(json.dumps(kept))
        self.assertIsNone(self.art.find_game("ps5", "Ember Fall"))
        self.assertGreater(self.pages().count("jeuRecherche.php"), searches)

    def test_the_games_db_is_asked_for_what_screenscraper_has_not(self):
        system = "Sony - PlayStation Portable"
        self.art.games_key = "key"
        self.upstream.games = {
            "code": 200,
            "remaining_monthly_allowance": 950,
            "data": {"games": [
                {"id": 41, "game_title": "Moon Garden 2", "platform": 13},
                {"id": 40, "game_title": "Moon Garden", "platform": 13},
            ]},
            "include": {"boxart": {
                "base_url": {"original": "https://cdn.thegamesdb.example/o/", "large": "https://cdn.thegamesdb.example/l/"},
                "data": {
                    "40": [
                        {"type": "boxart", "side": "front", "filename": "boxart/front/40-1.jpg"},
                        {"type": "boxart", "side": "back", "filename": "boxart/back/40-1.jpg"},
                    ],
                    "41": [{"type": "boxart", "side": "back", "filename": "boxart/back/41-1.jpg"}],
                },
            }},
        }
        # ScreenScraper has no Moon Garden: the other's back, a JPEG.
        self.assertEqual(self.art.picture(system, "Moon Garden (USA).iso", "back"), JPEG + b"40-1.jpg")
        search = next(q for page, q in self.upstream.calls if page == "ByGameName")
        self.assertEqual((search["name"], search["filter[platform]"], search["apikey"]), ("Moon Garden", "13", "key"))
        self.assertEqual(self.art.games_left, 950)
        # Again, and its front: one search in all, each picture fetched once.
        calls = len(self.upstream.calls)
        self.assertEqual(self.art.picture(system, "Moon Garden (USA).iso", "back"), JPEG + b"40-1.jpg")
        self.assertEqual(len(self.upstream.calls), calls)
        self.assertEqual(self.art.picture(system, "Moon Garden (USA).iso", "front"), JPEG + b"40-1.jpg")
        self.assertEqual(self.pages().count("ByGameName"), 1)
        # It has no spines, and what ScreenScraper has is not asked of it.
        self.assertIsNone(self.art.picture(system, "Moon Garden (USA).iso", "side"))
        self.art.picture(system, "Quiet Bay", "back")
        self.assertEqual(self.pages().count("ByGameName"), 1)
        # The browser lists it, by its own name.
        listed = json.loads(self.art.listing())
        game = next(g for g in listed["games"] if g["name"] == "Moon Garden")
        self.assertEqual((game["system"], len(game["pictures"])), (system, 2))
        self.assertEqual(self.art.kept_picture(game["pictures"][0]["file"])[:3], JPEG[:3])
        # When it does not answer nothing is kept as missing, it is left alone
        # for an hour, and whoever asks is told that nobody knows.
        self.upstream.games_status = 403
        for name in ("Comet Post", "Starfall"):
            with self.assertRaises(art_server.CannotSay):
                self.art.picture(system, name, "back")
        self.assertEqual(self.pages().count("ByGameName"), 2)
        self.assertIn("TheGamesDB is not asked before 1970-01-01 01:16 UTC", self.art.health())
        self.upstream.games_status = 200
        self.now[0] += art_server.GAMES_REST + 1
        self.upstream.games["data"]["games"] = [{"id": 50, "game_title": "Comet Post", "platform": 13}]
        self.upstream.games["include"]["boxart"]["data"] = {
            "50": [{"type": "boxart", "side": "back", "filename": "boxart/back/50-1.jpg"}]
        }
        self.assertEqual(self.art.picture(system, "Comet Post", "back"), JPEG + b"50-1.jpg")
        self.assertNotIn("not asked before", self.art.health())
        # An answer that is no list of games: the same.
        self.upstream.games = []
        with self.assertRaises(art_server.CannotSay):
            self.art.picture(system, "Starfall", "back")
        self.assertIsNone(self.art.picture(system, "Starfall", "side"))  # it has no spines

    def test_a_spent_allowance_is_waited_for(self):
        system = "Sony - PlayStation Portable"
        self.art.games_key = "key"
        boxes = [{"type": "boxart", "side": side, "filename": side + ".jpg"} for side in ("front", "back")]
        self.upstream.games = {
            "remaining_monthly_allowance": 1,
            "data": {"games": [{"id": 40, "game_title": "Moon Garden"}]},
            "include": {"boxart": {
                "base_url": {"large": "https://cdn.thegamesdb.example/l/"}, "data": {"40": boxes}}},
        }
        self.assertEqual(self.art.picture(system, "Moon Garden", "back"), JPEG + b"back.jpg")
        # The month's thousand questions are spent, and it says for how long:
        # there is none until then, and it is not asked again in vain.
        self.upstream.games = {"remaining_monthly_allowance": 0, "allowance_refresh_timer": 9 * 86400}
        self.upstream.games_status = 429
        searches = self.pages().count("ByGameName")
        self.assertIsNone(self.art.picture(system, "Starfall", "back"))
        self.now[0] += 8 * 86400
        self.assertIsNone(self.art.picture(system, "Comet Post", "back"))
        self.assertEqual(self.pages().count("ByGameName"), searches + 1)
        self.assertIn("allowance left: 0\nTheGamesDB is not asked before", self.art.health())
        # A game it named before is not kept from its other picture by that.
        self.assertEqual(self.art.picture(system, "Moon Garden", "front"), JPEG + b"front.jpg")
        # Nothing was kept as missing: the first to ask in the new month has it.
        self.now[0] += 86400 + 1
        self.upstream.games_status = 200
        self.upstream.games = {"data": {"games": [{"id": 41, "game_title": "Starfall"}]},
                               "include": {"boxart": {
                                   "base_url": {"large": "https://cdn.thegamesdb.example/l/"},
                                   "data": {"41": boxes}}}}
        self.assertEqual(self.art.picture(system, "Starfall", "back"), JPEG + b"back.jpg")
        # However long it says, never more than a month; its pictures' server
        # not answering is another matter, and an hour's.
        self.upstream.games = {"remaining_monthly_allowance": 0, "allowance_refresh_timer": 1 << 40}
        self.upstream.games_status = 429
        self.assertIsNone(self.art.picture(system, "Comet Post", "back"))
        self.assertEqual(self.art.games_rest["search"], self.now[0] + art_server.GAMES_MONTH)
        self.upstream.games_pictures = 500
        with self.assertRaises(art_server.CannotSay):
            self.art.picture(system, "Starfall", "front")
        self.assertEqual(self.art.games_rest["picture"], self.now[0] + art_server.GAMES_REST)

    def test_discs_and_cartridges(self):
        system = "Sony - PlayStation"
        discs = [{"type": "support-2D", "region": region, "support": number}
                 for region, number in (("jp", "1"), ("us", "2"), ("us", "1"), ("eu", "3"))]
        self.upstream.spelled = {
            "Long Road": [{"id": "500", "noms": [{"region": "us", "text": "Long Road"}], "medias": discs}],
            "Quiet Bay": [{"id": "501", "noms": [{"region": "us", "text": "Quiet Bay"}],
                           "medias": [{"type": "support-2D", "region": "eu"},
                                      {"type": "support-2D", "region": "us", "support": "1"}]}],
        }

        def asked(name):
            self.art.picture(system, name, "media")
            media = self.upstream.calls[-1][1]
            return media["media"], media["maxheight"]

        self.assertEqual(asked("Long Road (USA)"), ("support-2D(us)[1]", "512"))
        self.assertEqual(asked("Long Road (USA) (Disc 2).chd"), ("support-2D(us)[2]", "512"))
        self.assertEqual(asked("Long Road (Japan) (Disc 1)"), ("support-2D(jp)[1]", "512"))
        # The disc in hand of another region's before the region's other disc.
        self.assertEqual(asked("Long Road (USA) (Disc 3)"), ("support-2D(eu)[3]", "512"))
        self.assertEqual(self.art.picture(system, "Long Road (USA) (Disc 4)", "media"),
                         PNG + b"support-2D(us)[1]")
        self.assertEqual(asked("Quiet Bay (Europe) (Disc 1)"), ("support-2D(eu)", "512"))
        # Each once, whoever wants it, and shown in the browser.
        calls = len(self.upstream.calls)
        self.assertEqual(self.art.picture(system, "Long Road (USA) (Disc 2)", "media"),
                         PNG + b"support-2D(us)[2]")
        self.assertEqual(len(self.upstream.calls), calls)
        listed = json.loads(self.art.listing())
        road = next(g for g in listed["games"] if g["name"] == "Long Road")
        self.assertEqual({(p["kind"], p["region"]) for p in road["pictures"]},
                         {("media", "us 1"), ("media", "us 2"), ("media", "jp 1"), ("media", "eu 3")})
        self.assertEqual(self.art.kept_picture("57-500-support-2D-us_2.png"), PNG + b"support-2D(us)[2]")

    def test_which_disc_a_file_is(self):
        for name, number in (
            ("Long Road (USA) (Disc 2).chd", "2"), ("Long Road CD1.bin", "1"), ("long_road_disc03.iso", "3"),
            ("Long Road (Disk 2 of 4)", "2"), ("Quiet Bay (USA)", ""), ("Mega CD 32X Demo", ""),
            ("Long Road [Disc2of4].gdi", "2"), ("Long Road Disc 2office", ""),
            ("Discovery 2", ""), ("Compact Disc", ""), ("ABCD 2", ""),
        ):
            self.assertEqual(art_server.disc_number(name), number, name)

    def test_a_game_kept_before_there_were_discs_is_looked_through_once(self):
        system = "Sony - PlayStation Portable"
        self.assertIsNotNone(self.art.picture(system, "Quiet Bay", "back"))
        path = next((Path(self.folder.name) / "games").glob("*.json"))
        kept = json.loads(path.read_text())
        self.assertIn("support-2D", kept.pop("types"))  # as an older server wrote it
        path.write_text(json.dumps(kept))
        self.assertIsNotNone(self.art.picture(system, "Quiet Bay (Europe)", "back"))
        self.assertEqual(self.pages().count("jeuInfos.php"), 0)
        # An answer that cannot be read is no answer; then, its disc.
        self.upstream.by_number["7000"] = b"<html>closed</html>"
        with self.assertRaises(art_server.TryLater):
            self.art.picture(system, "Quiet Bay", "media")
        self.upstream.by_number["7000"] = json.dumps({"response": {"jeu": {
            "id": "7000", "noms": [{"region": "us", "text": "Quiet Bay"}],
            "medias": [{"type": "support-2D", "region": "us"}, {"type": "box-2D-back", "region": "us"}],
        }}}).encode()
        self.assertEqual(self.art.picture(system, "Quiet Bay", "media"), PNG + b"support-2D(us)")
        self.assertEqual(self.pages().count("jeuInfos.php"), 2)
        self.assertEqual(self.art.picture(system, "Quiet Bay", "media"), PNG + b"support-2D(us)")
        self.assertIsNotNone(self.art.picture(system, "Quiet Bay", "back"))
        self.assertEqual(self.pages().count("jeuInfos.php"), 2)
        # One it has no more keeps what was known of it, and is not asked for again.
        kept.pop("types", None)
        kept["id"] = "7009"
        path.write_text(json.dumps(kept))
        for _ in range(2):
            self.assertIsNone(self.art.picture(system, "Quiet Bay", "media"))
        self.assertEqual(self.pages().count("jeuInfos.php"), 3)
        self.assertEqual(self.art.picture(system, "Quiet Bay", "back"), PNG + b"box-2D-back(us)")

    def test_a_busy_screenscraper_is_asked_once_more(self):
        answers = [500, 200, 200, 200]
        real = self.upstream.__call__

        def flaky(url, limit):
            status = answers.pop(0) if answers else 200
            return (status, b"") if status != 200 else real(url, limit)

        self.art.get = flaky
        system = "Sony - PlayStation Portable"
        self.assertEqual(self.art.picture(system, "Quiet Bay", "back"), PNG + b"box-2D-back(us)")

    def test_a_blank_sheet_is_not_a_picture(self):
        self.assertTrue(art_server.is_blank(flat_png()))
        self.assertFalse(art_server.is_blank(PNG + b"box-2D-back(us)"))
        system = "Sony - PlayStation Portable"
        # Its own region's back is a blank sheet: the next region's is taken.
        self.upstream.blank = {"box-2D-back(us)"}
        self.assertEqual(self.art.picture(system, "Quiet Bay (USA)", "back"), PNG + b"box-2D-back(eu)")
        self.assertEqual(self.pages().count("mediaJeu.php"), 2)
        # Again: the blank is remembered, nothing is asked.
        self.assertEqual(self.art.picture(system, "Quiet Bay (USA)", "back"), PNG + b"box-2D-back(eu)")
        self.assertEqual(self.pages().count("mediaJeu.php"), 2)
        # Every region blank: none, and the browser does not list it.
        self.upstream.blank = {"box-2D-side(eu)"}
        self.assertIsNone(self.art.picture(system, "Quiet Bay (USA)", "side"))
        self.assertEqual(json.loads(self.art.listing())["kept"]["pictures"], 1)
        # One kept by an older server is forgotten when the server starts.
        old = Path(self.folder.name) / "pictures" / "61-7000-box-2D-back-us.png"
        (Path(self.folder.name) / "pictures" / "61-7000-box-2D-back-us.none").unlink()
        old.write_bytes(flat_png())
        self.assertEqual(self.art.drop_blanks(), 1)
        self.assertFalse(old.exists())
        self.assertTrue(old.with_suffix(".none").exists())

    def test_the_browser_lists_what_is_kept(self):
        system = "Sony - PlayStation Portable"
        self.art.picture(system, "Quiet Bay (Europe).iso", "back")
        self.art.picture(system, "Quiet Bay (Europe).iso", "side")
        listed = json.loads(self.art.listing())
        self.assertEqual(listed["kept"]["games"], 1)
        self.assertEqual(listed["kept"]["pictures"], 2)
        self.assertEqual(listed["systems"], [{"key": system, "games": 1}])
        game = listed["games"][0]
        self.assertEqual((game["name"], game["system"], game["id"]), ("Quiet Bay", system, "7000"))
        self.assertEqual(sorted(p["kind"] for p in game["pictures"]), ["back", "side"])
        file = next(p["file"] for p in game["pictures"] if p["kind"] == "back")
        self.assertEqual(self.art.kept_picture(file), PNG + b"box-2D-back(eu)")
        # Only kept pictures, by their own names: nothing else of the machine.
        for name in ("../games/x.png", "..%2Fx.png", "systems.json", "61-7000-box-2D-back-eu.none"):
            self.assertIsNone(self.art.kept_picture(name))
        # Browsing asked ScreenScraper nothing more.
        self.assertEqual(self.pages().count("mediaJeu.php"), 2)

    def test_an_answer_that_broke_off_is_no_answer(self):
        def source(answer):
            "A server that sends just that to whoever comes first, and hangs up."
            listener = socket.socket()
            listener.bind(("127.0.0.1", 0))
            listener.listen(1)

            def run():
                with listener:
                    peer, _ = listener.accept()
                    with peer:
                        peer.recv(65536)
                        peer.sendall(answer)

            threading.Thread(target=run, daemon=True).start()
            return "http://127.0.0.1:%d/picture" % listener.getsockname()[1]

        ok = b"HTTP/1.1 200 OK\r\n"
        self.assertEqual(
            art_server.http_get(source(ok + b"Content-Length: 5\r\n\r\nwhole"), 1000), (200, b"whole"))
        # What ScreenScraper refuses with still comes back as its status.
        self.assertEqual(
            art_server.http_get(source(b"HTTP/1.1 430 Quota\r\nContent-Length: 90\r\n\r\ncut"), 1000)[0],
            430)
        cut_short = [
            ok + b"Content-Length: 100\r\n\r\n" + PNG,  # a picture, and not all of it
            ok + b"Transfer-Encoding: chunked\r\n\r\n64\r\n" + PNG,
            b"HTTP/1.1 2",
            b"",
        ]
        for answer in cut_short:
            with self.assertRaises(art_server.TryLater, msg=answer):
                art_server.http_get(source(answer), 1000)
        # More than the limit is for the caller to refuse, as before.
        long = art_server.http_get(source(ok + b"Content-Length: 40\r\n\r\n" + b"x" * 40), 10)
        self.assertEqual(long, (200, b"x" * 11))

    def test_a_request_waits_only_so_long_for_its_turn(self):
        system = "Sony - PlayStation Portable"
        self.art.wait_for = 0.05
        self.art.upstream.acquire()  # a source that takes its time has the turn
        try:
            with self.assertRaises(art_server.TryLater):
                self.art.picture(system, "Quiet Bay", "back")
        finally:
            self.art.upstream.release()
        # Nothing was asked, and nothing is remembered of it.
        self.assertEqual(self.upstream.calls, [])
        self.assertEqual(os.listdir(Path(self.folder.name) / "pictures"), [])
        self.assertEqual(os.listdir(Path(self.folder.name) / "games"), [])
        self.assertEqual(self.art.waiting, 0)
        self.assertEqual(self.art.picture(system, "Quiet Bay", "back"), PNG + b"box-2D-back(us)")

    def test_only_so_many_wait_at_once(self):
        system = "Sony - PlayStation Portable"
        self.art.max_waiting = 2
        self.art.wait_for = 30
        got = []
        self.art.upstream.acquire()
        waiters = [
            threading.Thread(target=lambda: got.append(self.art.picture(system, "Quiet Bay", "back")))
            for _ in range(2)
        ]
        try:
            for waiter in waiters:
                waiter.start()
            until = time.monotonic() + 10
            while self.art.waiting < 2 and time.monotonic() < until:
                time.sleep(0.005)
            self.assertEqual(self.art.waiting, 2)
            # The third is told at once, not after the thirty seconds.
            start = time.monotonic()
            with self.assertRaises(art_server.TryLater):
                self.art.picture(system, "Quiet Bay", "back")
            self.assertLess(time.monotonic() - start, 5)
        finally:
            self.art.upstream.release()
            for waiter in waiters:
                waiter.join(10)
        # Those that waited had their turn, one after the other.
        self.assertEqual(got, [PNG + b"box-2D-back(us)"] * 2)
        self.assertEqual(self.art.waiting, 0)

    def test_the_pictures_kept_are_not_counted_for_every_request(self):
        system = "Sony - PlayStation Portable"
        self.assertEqual(self.art.pictures_kept(), 0)
        # One that came is counted at once.
        self.art.picture(system, "Quiet Bay", "back")
        self.assertEqual(self.art.pictures_kept(), 1)
        with unittest.mock.patch.object(art_server.os, "scandir", wraps=os.scandir) as scan:
            for _ in range(20):
                self.assertEqual(self.art.pictures_kept(), 1)
            self.assertEqual(scan.call_count, 0)
            # One put there by hand is seen within half a minute.
            (Path(self.folder.name) / "pictures" / "61-7000-box-2D-side-eu.png").write_bytes(PNG)
            (Path(self.folder.name) / "pictures" / "61-7000-box-2D-back-eu.none").write_bytes(b"")
            self.assertEqual(self.art.pictures_kept(), 1)
            self.now[0] += art_server.HEALTH_FOR + 1
            self.assertEqual(self.art.pictures_kept(), 2)
            self.assertEqual(self.art.pictures_kept(), 2)
            self.assertEqual(scan.call_count, 1)

    def test_an_address_is_limited_by_the_hour(self):
        limiter = art_server.Limiter(2)
        self.assertTrue(limiter.allow("a", 0.0))
        self.assertTrue(limiter.allow("a", 1.0))
        self.assertFalse(limiter.allow("a", 2.0))
        self.assertTrue(limiter.allow("b", 2.0))
        self.assertTrue(limiter.allow("a", 3601.5))

    def test_the_pages_it_serves(self):
        limiter = art_server.Limiter(3)
        handler = art_server.make_handler(self.art, limiter, False)
        httpd = art_server.Listener(("127.0.0.1", 0), handler)
        thread = threading.Thread(target=httpd.serve_forever, daemon=True)
        thread.start()
        base = "http://127.0.0.1:%d" % httpd.server_address[1]

        def get(path):
            try:
                with urllib.request.urlopen(base + path, timeout=10) as answer:
                    return answer.status, answer.read(), answer.headers.get("Content-Type")
            except urllib.error.HTTPError as error:
                with error:
                    return error.code, error.read(), None

        try:
            psp = urllib.parse.quote("Sony - PlayStation Portable")
            self.assertEqual(get("/v1/health")[:2], (200, b"ok\npictures kept: 0\nasked ScreenScraper: 0\n"))
            self.assertEqual(get("/v1/cover?system=Vectrex&name=Quiet+Bay")[0], 400)
            status, body, kind = get("/v1/cover?system=%s&name=Quiet+Bay&kind=back" % psp)
            self.assertEqual((status, body, kind), (200, PNG + b"box-2D-back(us)", "image/png"))
            self.assertEqual(get("/v1/cover?system=%s&name=Moon+Garden" % psp)[0], 404)
            self.assertEqual(get("/v1/health")[1].split(b"\n")[1], b"pictures kept: 1")
            self.upstream.status = 430
            self.assertEqual(get("/v1/cover?system=%s&name=Comet+Post" % psp)[0], 503)
            self.assertEqual(get("/v1/cover?system=%s&name=Quiet+Bay" % psp)[0], 429)
            # Not known, for a source that does not answer: said to an ORION
            # that asks for it, "none" to one that does not know the answer.
            limiter.per_hour = 9
            self.upstream.status = 200
            self.art.games_key = "key"
            self.upstream.games_status = 500
            page = "/v1/cover?system=%s&name=Moon+Garden" % psp
            self.assertEqual(get(page + "&sure=1")[0], 424)
            self.assertEqual(get(page)[0], 404)
            self.assertEqual(get(page + "&kind=side&sure=1")[0], 404)
            # The login never leaves the server.
            self.assertNotIn(b"secret", body)
            # The browser is not served unless asked for.
            self.assertEqual(get("/browse/")[0], 404)
            self.assertEqual(get("/browse/list.json")[0], 404)
        finally:
            httpd.shutdown()
            httpd.server_close()

    def test_a_player_who_hangs_up_is_not_worth_a_word(self):
        listener = art_server.Listener(("127.0.0.1", 0), art_server.BaseHTTPRequestHandler)
        try:
            for error, words in ((BrokenPipeError(), 0), (ConnectionResetError(), 0), (KeyError("x"), 1)):
                with unittest.mock.patch.object(ThreadingHTTPServer, "handle_error") as said:
                    try:
                        raise error
                    except Exception:
                        listener.handle_error(None, ("127.0.0.1", 1))
                    self.assertEqual(said.call_count, words, error)
        finally:
            listener.server_close()


if __name__ == "__main__":
    unittest.main()
