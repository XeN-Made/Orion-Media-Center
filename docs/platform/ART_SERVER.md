# The art server

ORION finds most case backs at sources anyone may ask (GameTDB, the OPL art
collection, XboxUnity). PSP, PS4 and PS5 games have no such source.
[ScreenScraper](https://www.screenscraper.fr) has them, but answers only to a
developer login, and a login cannot be in an open-source app.

`tools/art-server/art_server.py` stands between the two. It holds the login,
asks ScreenScraper for a game by its system and name, and keeps every picture
it fetched in a folder. A picture is asked of ScreenScraper once; everyone
after gets the kept copy. What ScreenScraper has not is remembered for a
month.

ORION asks it only when no free source had a full cover, and only for games
shown as 3D cases with Case backs on.

## What ORION sends

For each game without a back: its system, and its file name (a console
title: its name). Nothing else, and nothing about the player. The server
sees the address the request came from, as any web server does; it writes no
log of requests.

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

`SCREENSCRAPER_USER` and `SCREENSCRAPER_PASSWORD`, when set, add a member's
own login, which raises what ScreenScraper allows.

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

## What it answers

| Request | Answer |
| --- | --- |
| `GET /v1/cover?system=<system>&name=<game>&kind=back` | The picture (PNG). `kind` is `back`, `side` (the spine), `front` or `texture` |
| | `404` none; `400` a system or kind it does not know; `429` asked too often; `503` ScreenScraper is closed, busy or refused the login |
| `GET /v1/health` | `ok`, how many pictures are kept, how often ScreenScraper was asked |

`system` is the name ORION knows a system by (`Sony - PlayStation Portable`),
or `ps4` and `ps5` for the console's own games. The table of systems is at
the top of the script; ScreenScraper's own list corrects its numbers when it
can be read.

## Telling ORION where it is

`<state folder>/art-server.txt` (on the console: `/data/orion/art-server.txt`)
holds the address on its first line, `https://art.example.org`. With no such
file ORION uses the address built in (`kArtServer` in
`src/orion/art_fetcher.cpp`), which is empty until a public one exists: then
nothing is asked.

A game the server had nothing for is not asked again
(`<art folder>/tried-full.txt`); Settings, Look for case backs again asks
anew.

## Limits to know

- Games are matched by name. A game whose file is named unlike its title, or
  that shares a name with another, may get no back or the wrong one.
- ScreenScraper limits how much one login may ask in a day. A first run over
  a large library fills the folder slowly; after that it is quick.
- ScreenScraper's terms ask that the app stay free. Read them before running
  a server for others, in particular what they say about keeping copies.
- `python3 -m unittest tests.test_art_server` tests it with ScreenScraper
  played by a function; it has not been run against the real service here.
