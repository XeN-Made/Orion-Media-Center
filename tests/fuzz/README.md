# Fuzz programs

Each program here feeds one family of ORION's readers with input no player or
server would send on purpose: files a player may edit or break, pictures and
songs, archives, answers from the network, the SMB share's messages. They run
under the address and undefined-behaviour sanitizers, so a read past the end,
a leak or an overflow stops the run with a report.

```bash
make fuzz                                  # every program, a minute each, side by side
FUZZ_SECONDS=600 make fuzz                 # longer
make fuzz FUZZ_PROGRAMS='audio pictures'   # only these
FUZZ_SECONDS=0 make fuzz                   # only the starting inputs, once: a few seconds
```

| Program | What it feeds |
| --- | --- |
| `json` | Every reader of JSON: titles' metadata, themes, playlists, the answers of RomM, SteamGridDB, ShadowMountPlus and GitHub |
| `text` | Every reader of plain text: language and theme files, FTP replies, share addresses, release notes, the names art is matched by |
| `headers` | Binary headers: `param.sfo`, discs, packages, moving pictures, the head of a ZIP |
| `zip`, `rar` | The ZIP reader and the RAR5 planner (updates, downloaded games) |
| `pictures` | Picture decoding as covers go through it, stills and moving ones |
| `kept_files` | The files ORION keeps (`library.json`, favourites, shares, the look), written and read back |
| `page` | The page ORION serves on the home network, and the small readers around it |
| `audio` | The music decoders: Ogg Vorbis, ATRAC9, WAV |
| `smb` | The SMB share's message handler, a whole conversation at a time; a file-system call that leaves the shared folder counts as a crash |

A run starts from the repository's own fixtures and from `found/<program>/`,
and keeps what it learns in `build/fuzz/corpus/` for the next run. It needs
clang with libFuzzer, which comes with the sanitizers the unit tests use.

## When a program finds something

The input is left in `build/fuzz/findings/<program>/` and the report in
`build/fuzz/<program>.log`; `build/fuzz/bin/<program> <file>` shows it again.
Fix the fault, give it a case in a unit test, and move the input to
`found/<program>/`: every later run goes over it first.

## A new reader

Call it from the program that feeds its kind of input, or add a program: a
file `<name>_fuzz.cpp` with `LLVMFuzzerTestOneInput`; `tools/fuzz.sh` builds
every one it finds. What a program may start from is listed in that script.
