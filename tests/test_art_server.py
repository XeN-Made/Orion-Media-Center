# ORION Media Center - Tests: the art server keeps what ScreenScraper answers and asks once.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# ScreenScraper is played by a function: no network. The games are invented.

import importlib.util
import json
import os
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

    def __call__(self, url, limit):
        parts = urllib.parse.urlsplit(url)
        query = {k: v[0] for k, v in urllib.parse.parse_qs(parts.query).items()}
        page = parts.path.rsplit("/", 1)[-1]
        self.calls.append((page, query))
        if parts.netloc == "api.thegamesdb.net":
            return self.games_status, json.dumps(self.games).encode()
        if parts.netloc == "cdn.thegamesdb.example":
            return 200, JPEG + page.encode()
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
        # When it refuses (the allowance spent) nothing is kept as missing,
        # and it is left alone for an hour.
        self.upstream.games_status = 403
        self.assertIsNone(self.art.picture(system, "Comet Post", "back"))
        self.assertIsNone(self.art.picture(system, "Starfall", "back"))
        self.assertEqual(self.pages().count("ByGameName"), 2)
        self.upstream.games_status = 200
        self.now[0] += art_server.GAMES_REST + 1
        self.upstream.games["data"]["games"] = [{"id": 50, "game_title": "Comet Post", "platform": 13}]
        self.upstream.games["include"]["boxart"]["data"] = {
            "50": [{"type": "boxart", "side": "back", "filename": "boxart/back/50-1.jpg"}]
        }
        self.assertEqual(self.art.picture(system, "Comet Post", "back"), JPEG + b"50-1.jpg")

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
        handler = art_server.make_handler(self.art, art_server.Limiter(3), False)
        httpd = ThreadingHTTPServer(("127.0.0.1", 0), handler)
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
            # The login never leaves the server.
            self.assertNotIn(b"secret", body)
            # The browser is not served unless asked for.
            self.assertEqual(get("/browse/")[0], 404)
            self.assertEqual(get("/browse/list.json")[0], 404)
        finally:
            httpd.shutdown()
            httpd.server_close()


if __name__ == "__main__":
    unittest.main()
