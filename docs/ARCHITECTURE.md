# Architecture

The whole kit (renderer, motion, widgets, sound, input) is about eight
thousand lines of plain C++ that you can read in an afternoon.
It is immediate mode: every frame, a screen computes rectangles and records
shapes; one OpenGL program draws them. There is no widget tree, no layout
engine and no scripting layer.

## Layers

```mermaid
flowchart TB
    subgraph app["The app"]
        main["src/main.cpp<br/>frame loop"]
        shell["app/shell<br/>L1/R1 switcher, info panel, settings"]
        tour["app/tour<br/>scripted input, pictures, statistics"]
        concepts["concepts/*.cpp<br/>one file per design"]
    end
    subgraph kit["The kit (take this into your own app)"]
        ui["ui/<br/>fonts, glyphs, motion, themes, widgets"]
        gfx["gfx/<br/>draw list, batch, backdrops, renderer"]
        audio["audio/<br/>mixer, cues, sound bank, music"]
        core["core/<br/>input, tweens, settings, save files"]
    end
    subgraph platform["Platform"]
        ps5["platform/ps5<br/>EGL display, pad, audio out, system"]
        host["host/<br/>PC renderer for pictures, clips and tests"]
    end
    main --> shell --> concepts
    main --> tour --> shell
    concepts --> ui --> gfx
    concepts --> audio
    concepts --> core
    main --> ps5
    host --> shell
    gfx --> gl["OpenGL 4.6 (ps5-opengl on the console, Mesa on the PC)"]
```

Nothing above the platform layer knows which machine it runs on. The same
shell, designs and tour run on the console and, through `host/`, on a PC with
Mesa's software renderer. That is what makes fast iteration, unit tests and
the generated documentation possible.

## One frame

```mermaid
sequenceDiagram
    participant M as main loop
    participant P as pad
    participant S as shell
    participant D as active design
    participant R as renderer
    participant A as mixer (audio thread)
    M->>P: read every buffered sample
    M->>S: update(input, dt)
    S->>D: update(input, dt, feedback)
    D-->>S: cues, rumble
    M->>A: play the cues in the design's sound set
    M->>S: compose(renderer)
    S->>D: draw(frame)
    D-->>S: backdrop spec, scene list, overlay list
    S->>R: backdrop, scene, [glass], overlay, post, chrome
    M->>R: present(framebuffer 0)
    M->>M: swap (vsync paces the loop)
```

- **Update** owns all state and all animation: springs advance by `dt`,
  which is measured frame start to frame start and clamped so a hitch cannot
  teleport anything.
- **Draw** is pure. A design reads its state and fills a `Frame`. The shell
  may call it more than once per frame (both designs are drawn during a
  switch).
- **Present** uploads the frame's instances once and issues one instanced
  draw per *run*: a stretch of shapes that share a clip rectangle and a
  texture. A typical screen is 2 to 15 draw calls.

## Rendering

| Piece | What it does |
| --- | --- |
| `gfx::DrawList` | Records instances (96 bytes each: rectangle, two colours, border colour, parameters) and applies clip, transform and opacity on the CPU as they are recorded |
| `gfx::GlBatch` | One vertex and fragment shader pair draws every instance as a quad; the fragment shader evaluates a signed distance function per shape, so edges are anti-aliased at any scale without multisampling |
| `gfx::Font` | Signed-distance-field atlases baked offline (`tools/bake-fonts.sh`), one single-channel texture per face, bound to fixed texture units so text never breaks a run |
| `gfx::Backdrop` | One full-screen triangle and a fragment shader with a mode switch: ten procedural backgrounds and two post overlays |
| `gfx::Renderer` | Plays a frame's layers in order and, on request, replays the layers so far into a 480 x 270 target, blurs it in four passes and exposes it as the glass texture |
| `gfx::Canvas` | An off-screen render target (the sample covers are rendered through one at start-up) |

Everything on screen, in every design and every theme, goes through these
classes and therefore through OpenGL. There is no second renderer, no CPU
rasteriser and no system UI in the picture.

## Sound

The mixer runs on its own thread (48 kHz, stereo, 32 voices, three buses, a
soft limiter). The game thread posts commands through a lock-free queue;
posting never blocks or allocates. Music is decoded on the main thread into a
ring buffer about 0.7 seconds ahead. See [SOUND.md](SOUND.md).

## Input

`platform/ps5/pad` reads every sample the controller buffered since the last
frame. `core/input` folds them into one `InputFrame`: press edges are
accumulated across samples (a tap shorter than a frame still registers),
directions repeat while held, sticks get a radial dead zone, and a controller
that disconnects or is taken by the system overlay releases everything.

## The ORION app

ORION ships one design, the library (`src/concepts/library.cpp`). That file
keeps what only a screen can: its state, its components and its drawing. What
it decides lives in modules beside it that take plain values and have tests of
their own, so a rule can be read and checked without starting the screen:

| Module | What it decides |
| --- | --- |
| `core/letters` | How names are looked for, matched and put in order: as ORION's keyboard can type them, whatever their capitals, accents and typographic signs, in any script; what is drawn for a character the faces lack, and whether a name can be read at all |
| `core/netbios`, `core/ws_discovery` | How a PC is asked for on the network and what its answer says: its name, and which of its addresses can be reached from the console |
| `core/smb_errors` | What the SMB library's errors mean: a file refused, a PC that cannot be reached, or one that went away in the middle, of which nothing more is asked |
| `core/saver` | When what a press saved is written: after the frame, the last text of a file only, and the helper's errands after the files they need |
| `library/pictures` | Which pictures are loaded, kept and let go; the console and the PC preview share it |
| `library/case_shapes`, `library/medium_shapes` | What each system's games are sold in and on, in millimetres: the case or box (of the region the cover was printed for), the disc, cartridge, card or disk |
| `library/drive_games` | Games on drives: which are listed already (from another slot of the drive, as the archive they are in, or in a folder spelled with other capitals), where else a drive or a folder on it may be, box art's among them, whether another drive took its place, a game's move to the slot its drive is at, and which title the player already knows it as |
| `library/game_names` | What a file's name says: the game, its version, which disc or side it is; which version of a game is the best, and what tells games of one name apart |
| `library/game_files` | Which files are one game: a sheet and its tracks, a list and its discs, a whole folder; how large it is, and what goes with it |
| `library/game_set` | The list ORION keeps of the files of a game that is a folder on its server, and which of them an emulator is given |
| `library/title_notes` | What is kept of titles (stars, hidden ones, the tab, the label, the name and the emulator of each), in the order of their IDs: every cover in view finds its own in every frame |
| `orion/picture_wishes` | Which cells are in view, how a wide picture is cropped into a tile, which titles' pictures are asked of the system |
| `orion/tab_titles` | Which titles each tab holds, and so the numbers on the tabs: all the tabs from one walk over the library |
| `orion/last_question` | One question at a time for a slow network, on a thread of its own: the answer to the last one asked, and none once the player has gone back |
| `orion/kept_line` | A line that stays on screen (how the last scan went), kept with how it is said, so that another language can say it again |
| `orion/reasons` | Why something failed, in the language in use: ORION's own reasons, which the code below the screens gives in English, known by their shape |
| `orion/list_focus` | Which title has the focus once a tab's covers or the Continue playing row are laid out again: the same one, or its neighbour when it has left |
| `orion/files_here` | Which of the games kept on a server are on the console, from one reading of each folder |
| `orion/title_menu` | What the menus of a title and of the ticked titles offer, what Remove… is offered for, and which ticked titles are deleted together |
| `orion/folder_delete` | Which folders may be erased at all, and the erasing of a game that is one, beside the screen: what starts it goes last |
| `orion/game_sizes` | How large games are, those in several files a moment later: their sheets are read beside the screen |
| `orion/arrivals` | When the console is asked again for what was installed a moment ago, and how long a start waits for it |
| `orion/set_copy`, `orion/share_copy`, `orion/romm_copy` | How a game of several files is fetched from a network drive or from RomM: which files, in which order, under which names, and that nothing which looks like a game is left of a copy cut short |
| `orion/removal` | The question before a removal, the hold on Delete, the launch helper's request and its answer, and which deleted titles are back |
| `orion/title_records` | Which games the player has something of (a star, a name, a tab, a picture, play time), read from the files ORION keeps |
| `orion/missing_file` | Where the file of a game is as the game is about to start, and what is asked when it is not there |
| `orion/launch_request` | What the launch helper is asked for a start: each emulator the way it takes a game, coming back to ORION, the play time |
| `orion/hand_over` | What goes to the launch helper, in which order (the save state, the files of the title that starts, the request, the helper itself), and what went wrong with it |
| `orion/helper_watch` | Whether the launch helper runs, which ORION waits for before it closes for a start, a removal or its own update; and the firmware it says it does not know |
| `orion/helper_words` | What the launch helper's own messages read as in the language in use, sent along with each request: the helper knows only English |
| `orion/activity_panel` | What Activity says of each job (`activity_jobs`): sizes, speeds, what is left, in which order |
| `orion/unfinished` | What ends when ORION closes (`open_jobs`): the question before it does, the record of it, and what the next start says and clears |
| `orion/art_sources`, `orion/tried_list` | What an answer of a place box art comes from is worth (here, none, not for now, could not say), when such a place is left alone, and which games are not asked for again yet |
| `orion/case_box`, `orion/launch_scene`, `orion/medium_art` | Where the parts of a case land on screen as it turns, what happens when one opens, and what a disc or cartridge looks like without a picture of its own |
| `orion/machine_pictures`, `orion/machine_view`, `orion/machine_table` | The console or handheld a game goes into: which one a system's is, the layers of its picture (its lid, its light), where in it the game goes, and where a place in the machine is on the screen. The pictures and the table are made by `tools/machines` |
| `orion/fetch_text` | What a download brings and from where (a game of RomM or of a network drive, a save, a save state), in one wording for the note, the status line and Activity, and how many of the picked games came |
| `orion/monogram` | The letters a cover wears while its title has no picture: whole letters of any script, none the face lacks |
| `orion/text_entry` | What the keyboard types into: limits, hints, passwords, whole characters |

A new rule goes the same way: a function of plain values in `src/orion/`, a
test in `tests/unit/`, and a call from the design.

What the screen does only on a console (handing a start to the launch
helper, installing a game or a package off a network drive, RomM and
RetroArch's saves, updating itself, the pictures and covers it fetches) is
tested on a console that stands in. The design reaches a console through
`hui::sys`, the files its helper programs read and write, and the console's
FTP server. The tests link `tests/unit/stand_in_console.cpp` as `hui::sys`:
a `testing::StandInConsole` answers the ELF loader, the web, the network
drives and the clock from what a test put in it.
`tests/unit/console_scenes.hpp` runs the library on it beside an FTP server
of the test's own (`tests/unit/fake_ftp.hpp`), the test playing the helper
programs in the files ORION reads. What the design would take from
the console itself (its own folder, where the drives are, the ports it
serves on, its address) is a field of `library::Library` that a test names:
`app_dir`, `drives_root`, `key_page_port`, `package_port`,
`shadowmount_port`, `network_address`. On a console they keep their
defaults. The address it knows itself by, 127.0.0.1, is asked of
`net::own_address()` (`core/own_address.hpp`) wherever ORION connects to the
console's own services or serves them.

## Files

```
src/
  main.cpp            console entry point and frame loop
  app/                shell, tour, the Concept interface
  concepts/           the designs, one file each, and their registry
  library/            ORION's titles: the scan, the emulators' games, their pictures
  orion/              ORION's panels, downloads and copies, and the rules its screen decides by
  ui/                 fonts, glyphs, symbols, motion helpers, themes, widgets, pixel font, confetti
  ui/components/      the component library (lists, grids, dialogs, forms, indicators)
  gfx/                draw list, GL batch, fonts, backdrops, renderer, canvas
  audio/              mixer, cues and sound bank, music player, WAV decoder
  core/               input, tweens and springs, settings, save files, frame statistics
  demo/               invented sample content and its cover art
  platform/ps5/       EGL display, controller, audio output, system services
  runtime/            process heap and libc shims the OpenGL runtime needs
  third_party/stb/    stb_vorbis (music decoding)
host/                 PC renderer: pictures, clips, manifest
tests/unit/           GoogleTest suite (no OpenGL needed)
tools/                build, deploy, snapshots, media, fonts, audio checks
tooling/, runtime/    the native PS5 toolchain glue (from ps5-native-app-boilerplate)
assets/               baked fonts, sound effects by set, music, pictures of cases and consoles
docs/                 the guides; docs/media is generated; docs/platform is the build reference
```
