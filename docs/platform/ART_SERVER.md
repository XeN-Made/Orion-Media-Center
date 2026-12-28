# The art server

ORION finds most covers and case backs at sources anyone may ask (libretro's
thumbnails, GameTDB, the OPL art collection, XboxUnity). PSP, PS4 and PS5
games have no such source for their cases, and few systems have one for
their discs and cartridges.
[ScreenScraper](https://www.screenscraper.fr) has them, but answers only to a
developer login, and a login cannot be in an open-source app.

`tools/art-server/art_server.py` stands between the two. It holds the login,
asks ScreenScraper for a game by its system and name, and keeps every picture
it fetched in a folder. A picture is asked of ScreenScraper once; everyone
after gets the kept copy. What ScreenScraper has not is remembered for a
month.

ORION asks it only for what no free source has: the cover of a game, its
case's back and spine (games shown as 3D cases with Case backs on) and the
picture of its disc or cartridge.

## What ORION sends

For each of those: the game's system, and its file name (a console title:
its name). Where that finds nothing it asks once more by the title the
library shows, if that is another: RetroArch's playlists have one for arcade
games, whose files go by short names. Nothing else, and nothing about the
player. The server sees the address the request came from, as any web server
does; it writes no log of requests.

## Running it

It needs Python 3.9 or newer and nothing else.

```bash
export SCREENSCRAPER_DEVID=...          # the developer login ScreenScraper gave the app
export SCREENSCRAPER_DEVPASSWORD=...
python3 tools/art-server/art_server.py --cache /var/lib/orion-art --port 8787
```

| Option | Meaning |
| --- | --- |
| `--cache <folder>` | Where pictures are kept. Keep it across restarts: it is what spares ScreenScraper |
| `--host`, `--port` | Where it listens; `127.0.0.1:8787` unless told otherwise |
| `--per-hour <n>` | Requests one address may make in an hour (1500); more are answered 429 |
| `--trust-proxy` | Take the asker's address from `X-Forwarded-For`. Only behind your own web server |
| `--browse` | Also serve `/browse/`: a page to look through what is kept (`browse.html`, beside the script). It shows kept pictures only and asks ScreenScraper nothing |
| `--name-kept` | Ask what the games kept by an older server, without a name, are called (one request each), then stop |

`SCREENSCRAPER_USER` and `SCREENSCRAPER_PASSWORD`, when set, add a member's
own login, which raises what ScreenScraper allows.

`THEGAMESDB_KEY`, when set, adds [TheGamesDB](https://thegamesdb.net) as a
second source: a back or a front ScreenScraper has not (most PS5 games) is
looked for there, by the same system and name. It has no spines, discs or
cartridges, and its pictures are JPEG. A key has a monthly allowance (a
thousand searches), spent at one search a game: once it is gone TheGamesDB is
left alone until there is a new one, and what only it may have counts as
none. When it does not answer for another reason it is left alone for an
hour. `setup.sh` takes the key with `--thegamesdb`.

Keep the login in the service's environment (a systemd `EnvironmentFile`
only root can read), never in a file of this repository.

Put it behind a web server that speaks HTTPS and passes requests on, with
`--trust-proxy`, so that the limit counts players and not the web server:

```nginx
location /v1/ {
    proxy_pass http://127.0.0.1:8787;
    proxy_set_header X-Forwarded-For $remote_addr;
}
```

### On a rented machine, in one step

`tools/art-server/setup.sh` does all of the above on a Debian or Ubuntu
machine (the smallest one any host rents is enough), with Caddy for HTTPS:

1. Point the domain (`art.example.org`) at the machine's address.
2. Copy `tools/art-server/` to the machine and, as root, run
   `bash setup.sh art.example.org`. It asks for the login, keeps it in
   `/etc/orion-art.env` (root only), and starts the server as a service.
3. `https://art.example.org/v1/health` answers `ok`.

Behind Cloudflare's proxy (which hides the machine's address): let the
certificate be issued first with the proxy off, then turn the proxy on, set
SSL to Full (strict), and run `bash setup.sh art.example.org --cloudflare`
so the hourly limit counts players and not Cloudflare. Running the script
again also updates `art_server.py`; the login and the pictures are kept.

`--browse` adds the page at `https://art.example.org/browse/` behind the
name `orion` and a password the script asks for (only its hash is kept, in
`/etc/orion-art.browse`); `--browse-public` opens it to anyone. The pictures
are ScreenScraper's scans of other people's covers: read its terms before
showing them to the world.

## What it answers

| Request | Answer |
| --- | --- |
| `GET /v1/cover?system=<system>&name=<game>&kind=back` | The picture (PNG; JPEG from TheGamesDB). `kind` is `back`, `side` (the spine), `front`, `texture` or `media` (the disc or the cartridge itself, cut out; of several discs the one the name says, "(Disc 2)", else the first) |
| | `404` none; `400` a system or kind it does not know; `429` asked too often; `503` ScreenScraper is closed, busy or refused the login, its answer broke off, or too many requests are waiting for it (one is asked at a time; a request waits twenty seconds for its turn, and thirty-two may wait) |
| | With `&sure=1`: `424` in place of a `404` when TheGamesDB, which may have it, did not answer. ORION then asks again at its next start, and not only a month later |
| `GET /v1/health` | `ok`, how many pictures are kept, how often each source was asked, what is left of TheGamesDB's allowance and until when it is left alone |

`system` is the name ORION knows a system by (`Sony - PlayStation Portable`),
or `ps4` and `ps5` for the console's own games. The table of systems is at
the top of the script; ScreenScraper's own list corrects its numbers when it
can be read.

## Telling ORION where it is

`<state folder>/art-server.txt` (on the console: `/data/orion/art-server.txt`)
holds the address on its first line, `https://art.example.org`, or the word
`off` to ask no server at all. With no such file ORION uses the address
built in (`kArtServer` in `src/orion/art_fetcher.cpp`).

A game the server had nothing for is asked for again a month later. Until
then ORION keeps it in the art folder, with the time: `tried.txt` for the
box art, `tried-full.txt` for the back and spine of its case and
`tried-disc.txt` for its disc or cartridge. Settings, Look for case backs
again asks anew at once. The disc or cartridge is asked for once a game has
been looked at for a second or its case is opened, not for a whole library.

## Limits to know

- Games are matched by name. A game whose file is named unlike its title, or
  that shares a name with another, may get no back or the wrong one. Arcade
  games are the exception: ScreenScraper lists them by their files' short
  names, and the server asks by those first.
- ScreenScraper lists a back for games it has no scan of and sends a blank
  green sheet for it. The server takes such a sheet for none and tries the
  game's other regions; ORION refuses a one-colour back too.
- ScreenScraper limits how much one login may ask in a day. A first run over
  a large library fills the folder slowly; after that it is quick.
- ScreenScraper's terms ask that the app stay free. Read them before running
  a server for others, in particular what they say about keeping copies.
- `python3 -m unittest tests.test_art_server` tests it with ScreenScraper
  played by a function.
