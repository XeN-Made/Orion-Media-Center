# Performance on the console

A menu that drops frames feels broken however good it looks. The designs here
are built to hold 60 frames per second at 4K with a wide margin, and the tour
measures it (see [CONSOLE_VALIDATION.md](CONSOLE_VALIDATION.md)). This page
says what keeps a UI fast on PS5 through ps5-opengl, and what was measured.

## Where the time goes

A UI frame has three costs:

1. **Recording** (CPU): the design computes rectangles and appends instances.
   A screen is a few hundred to a few thousand 96-byte instances; this takes
   well under a millisecond.
2. **Submitting** (CPU, driver): one buffer upload and one draw call per run.
   This is the cost to watch: each draw call has a fixed price in the driver.
3. **Shading** (GPU): every instance is a quad whose fragment shader evaluates
   one small signed distance function. Backdrops shade every pixel of the
   screen once; the glass blur shades a 480 x 270 target five times.

## Rules that keep it fast

**Keep runs long.** A run is a stretch of instances that share a clip
rectangle and a texture; each run is one draw call.

- Text does not break a run: the font atlases sit on texture units of their
  own (`GlBatch::create_font_texture` returns a slot handle).
- An *image* starts a run and the next image with another texture starts
  another. Draw images of the same texture together; a grid of 24 different
  covers is 24 runs, which is fine.
- A clip rectangle starts a run. Clip a region (a scrolling list), not each
  row.
- A sheet in perspective (`push_plane`) starts a run, and so does a clip on it:
  one for a whole disc or label, not for each of its lines. It is a few
  uniforms, not a second program: on a console every program costs about half
  a second at start-up.
- `polygon` uses a second program and always starts a run. Prefer the SDF
  shapes (`triangle` with an angle, `arc`, `line`); they are also the only
  ones with anti-aliased edges.

**One mip level per texture.** Textures with mip chains leave ps5-opengl's
fast path. Every texture the kit creates sets `GL_TEXTURE_MAX_LEVEL` to 0.

**Orphan the instance buffer.** The batch re-specifies its buffer storage
before filling it each frame (`glBufferData(..., nullptr)` then
`glBufferSubData`). Reusing the same storage makes the driver wait for the
GPU to finish reading the previous frame.

**Never read the display surface back.** `glReadPixels` from framebuffer 0 is
a slow CPU path. The tour's pictures are drawn a second time into a small
off-screen target and read from there.

**Glass is cheap, but not free.** A frame that asks for glass replays the
backdrop and the scene into a 480 x 270 target and runs four blur passes.
That is a small fraction of a 4K frame, but ask for it only while a panel
that uses it is visible (`frame.glass = sheet_.value > 0.01f`).

**Backdrops are per-pixel.** At 4K the backdrop shader runs 8.3 million times
per frame. Keep a mode to a few dozen instructions, with constant loop
bounds, and no textures.

**Do nothing slow on the frame.** No file reads, no decoding, no shader
compilation after start-up. The sample covers are rendered once at launch;
fonts are baked offline; sounds are decoded at launch.

**What is saved is written beside the frames.** Settings are written for good
(`save::write_atomic`: a new file, flushed to the drive, then put in the old
one's place), and that takes a console's own drive a frame or two for each
file, whatever its size. ORION did it on the frame at every turn of a tab, every
star and every step of a slider, and up to six times as a game started: a
console's start log has frames of 40 to 65 ms at the pace at which tabs are
turned, and one of 134 ms as a game was started. `save::Saver`
(`src/core/saver.hpp`, made in `src/main.cpp`) writes on a thread of its own what
the frame hands to `save::write_soon`; `save::read_file` has it from that moment
on, and before ORION closes it waits for what is left. What a start leaves the
launch helper, and the helper itself, go to the ELF loader the same way
(`orion::HandOver`, `src/orion/hand_over.hpp`), so a busy loader holds up no
picture either. On a PC, a library of 4,000 games on an SSD: the frame in which
a tab was turned took 3.4 ms and takes 0.2, that of a start 3.3 and 0.1. Not
timed on a console yet.

**A library's pictures come from a worker.** `library::Pictures`
(`src/library/pictures.hpp`) keeps the titles' icons and covers, the sharp
and wide copies, the full covers of 3D cases and the disc of a game being
started, for the console and the PC preview alike. The files are read and
decoded on the decoder's thread; a frame makes at most three icons or covers
textures, sends what is larger in parts (below) and looks at no more than 24
decoded pictures. A texture let go is freed two frames later, because a card
may draw it once more. Of games' covers at most 512 stay (130 MB at the
worst): the ones longest out of view go first, and a design asks for them
again when they are back in view. Only a start's first pictures are loaded
apart: decoded while the start screen shows, and sent a dozen icons or one
case's picture a frame. The player's own background goes up there as well,
and the start screen stays until it is whole (two seconds at the most, once
all else is ready), so that the library does not open on the drawn sky and
jump. The cap and the frames with many pictures arriving have not been timed
on a console yet.

**A large picture goes up in parts.** ps5-opengl keeps its textures in the
graphics chip's own order and puts each pixel in its place itself, on the
thread that calls `glTexImage2D`. The driver's own code takes 7 ms for a
million pixels on a PC; the console's start log (frames of 36 to 38 ms where
2.6 million went up in one) makes it about 8 there. A background of 1920 x
1080 in one call is then a late frame by itself, and so is a full cover. The
batch therefore counts what a frame sends (`gfx::UploadRoom`), ORION allows
2 MB of pixels a frame, about 4 ms, and whatever is larger than an icon goes
up over as many frames as it takes (`gfx::RisingTexture` in
`src/gfx/uploads.hpp`): covers, discs, machines and backgrounds. None is
drawn before it is whole; what stood in its place stays until then. What the
player looks at goes first: the pictures of a game being started, then the
case in front, then its neighbours. The decoder is given that list anew on
every frame (`PictureDecoder::wish`), so what a run along the shelf passed by
is not decoded for nobody, and it rests while more than 16 MB wait to go up,
since the app's heap is fixed. The console's figure is worked
out from that log; frames with pictures going up in parts have not been
timed there yet.

**A picture is weighed before it is decoded.** A header may claim any size,
and a decoder allocates for the claim before it reads a pixel.
`library::decode_cost` (`src/library/icon.hpp`) says from the header what
decoding would hold at its peak: a picture over 288 MB is refused unread (an
8K PNG and a photograph of 50 megapixels fit), and those over 32 MB are
decoded one at a time, whichever threads ask. The self test logs the peak.

**The system's pictures are compared, not fetched again.** At launch ORION
goes over its copies of the home screen's backgrounds and HD pictures through
the console's own FTP server (`orion::BackdropCopies`), on a thread of its
own. Titles with no copy yet come first. A copy made before costs one `SIZE`
question, once that server's `SIZE` has named the same size as a folder's
listing; a server without `SIZE`, or one whose answer differs from the
listing, is asked by listings for the rest of the run. Each run writes how it
asked to `/data/orion/art-trace.txt` ("copies compared by size S, by listing
L"). Whether the console's server answers `SIZE` has not been seen on a
console yet. What that server does not give, or all of it where none runs, is
taken from the copies ORION's own helper made (`payload/playtime`), again
only where the size is another one.

**A list by size waits for no disc.** The size of one file is asked of the
drive there and then; a disc in several files takes reading its sheet first,
which a hard disk needs a moment for each time. `orion::GameSizes` reads those
on a thread of its own: they have no size until all are known, and the list is
put in order again then.

**A scan for emulators' games is searched for on a thread of its own.** Scan
for emulators (and every scan a design asks for after start-up) once ran
between two frames, and the screen stood still while every games folder was
read. `library::Rescan` (`src/library/rescan.hpp`) now runs the search over
its own copy of the installed titles; the frame that asked goes on, the status
line says "Looking for emulators and their games…", and the games join the
library on the frame after the search ends. While it runs the frames keep to
one core and the search to the others, as while the library is first read.
How long a scan takes, and how the frames hold meanwhile, has not been timed
on a console yet.

**Box art moves beside the frames.** Another box art folder takes along what
the one before holds, thousands of pictures. `orion::ArtMove`
(`src/orion/art_move.hpp`) copies them on a thread of its own; the folder
before stays the one in use until the last of them has come, so no cover is
missing meanwhile. How long a USB drive takes on a console has not been timed.

**What every cover asks is looked up, too.** Each cover in view asks in every
frame which tab its game was moved to, which label it wears and whether it is
starred. Lists walked from their start answered that: with ten thousand games
moved to a tab, two of these questions for 35 covers took 2.2 ms on a PC.
`library::TitleNotes` and `library::TitleSet` (`src/library/title_notes.hpp`)
keep the order of the IDs, answer all three in 0.005 ms, and take ten thousand
ticked games in one pass.

**A letter is looked up, not searched for.** Most of what a screen of text
costs is measuring it: each letter's width and its kerning with the one
before. `gfx::Font` keeps the Latin languages' letters in a table and looks
for a pair among those of its first letter only; searching all 36,000 pairs
of the display face for each letter was half of a library frame's processor
time on a PC.

**Allocate at start-up.** `DrawList` keeps its vectors between frames, so
recording allocates nothing once the lists have grown. Avoid building many
`std::string`s per frame; format numbers with `snprintf` into a stack buffer.

**Pictures that move are textures, not video.** A moving background
(`library/animation.hpp`) is decoded once, on a worker thread, one frame at
a time; each frame is shrunk to fit (at most 1280 on a side, 64 MB of frames
in all, refused when that would leave them under 320), queued (at most 8 MB
waiting, since the app's heap is fixed), sent in parts like any large picture
and its pixels let go. Playing it then only changes which texture one image uses:
no decoding and no uploads on the frame. The weather over the player's
picture (`orion/weather.hpp`) is at most 700 SDF shapes in the scene's one
run, laid out in the virtual canvas, so 4K costs no more than 1080p. Neither
has been timed on a console yet.

**A large picture for a short while.** The machine a game goes into
(`assets/machines`, up to 19 MB as a texture, and its lid beside it) is read
and decoded on a worker thread as the game's case opens, and let go when the
scene ends. It goes up in parts, the largest in ten frames, before every cover
that waits. The scene does not wait for one: a picture that is not there by the
time the game leaves its case is left out. How long that takes on a console has
not been measured yet; `boot.txt` says it after a start (`orion::StartTimes`).

**Frame time, not frame count.** Animation advances by measured time, clamped
to 50 ms, so a hitch (a system notification, a screenshot) costs one late
frame and no visible jump.

## Start-up

Start-up is not free, and it is paid again every time an app closes its
display and opens it again. Measured in ProsperoLight's launcher (four
programs, four fonts, twenty sounds, 3840 x 2160) on 2026-10-02:

| Step | Time after the launcher began to open |
| --- | --- |
| Display open (EGL, 4K surface) | 0.36 s |
| `Renderer::init`: the four programs | 3.6 s (each about 0.5 s, whatever its size) |
| Four fonts read and uploaded | 3.9 s |
| Sounds, controller, the screens built | 4.0 s |
| First frame presented | 5.8 s (the first `present` alone took 1.75 s) |

The log says how long each program took (`[HUI] program batch2d built in 561
ms`). Drawing every screen once before the first frame did not help: the
first draw costs the same whatever it draws (1.74 s, then 2 to 4 ms for each
further screen). The OpenGL runtime's shader cache did not shorten any of it.
These numbers were taken with an unbuffered log on `/data`, where every line
the runtime prints while compiling costs tens of milliseconds, so part of
each step is log writing; how much is not yet measured.

What follows from it:

- **Keep the splash picture until the first frame.** The OpenGL runtime hides
  it when the display opens, which leaves the screen black for all of the
  above. The build links with `--wrap=sceSystemServiceHideSplashScreen`,
  `src/runtime/runtime_shims.c` holds the request back, and
  `sys::hide_splash_screen()` (called after the first swap) lets it through.
- **Do not close the display for something short.** Reopening costs the whole
  table again.

## Budget

A 60 Hz frame is 16.67 ms. The app's log prints frame statistics every 600
frames (`[HUI] frames=600 avg=... p99=... max=... draws=... shapes=...`), and
the Pulse Dashboard design plots them live. Turn on "Show performance
overlay" in the Control Room design to see the numbers on any screen.

As a guide for a 4K UI on this renderer:

| Quantity | Comfortable | Look again |
| --- | --- | --- |
| Draw calls per frame | under 60 | over 150 |
| Instances per frame | under 6,000 | over 20,000 |
| Glass captures per frame | 0 or 1 | 2 (the info panel over a design that uses glass) |
| Pixels sent to textures per frame | none, or up to 2 MB as pictures come in | over 4 MB |

## Measured

<!-- BEGIN:measured -->
Measured on a PS5 on 2026-10-02 with `tools/console-tour.py` (build `044d909`,
every design's whole tour, 39,956 frames, about eleven minutes):

- Output 3840 x 2160 at 60 Hz, `"4.6 (Core Profile) Mesa 26.2.0" renderer="PS5 AGC"`.
- **Every design held 60 frames per second**: averages of 16.67 to 16.69 ms and
  no frame over 21.0 ms, including frosted glass, the theme changes and the
  Component Library's 74 draw calls.
- 266 pictures were taken on the console; the twelve compared by eye with the PC
  renders (designs, themes and component pages) match them.
- Audio: no output errors; six stream underruns, all during start-up.
- Heap: about 34 MB live at the end, no failed allocation.
- The app closed itself through the system; no crash report.

| # | Design | Frames | Average | Worst frame | Most draw calls | Most shapes |
| --- | --- | --- | --- | --- | --- | --- |
| 01 | `aurora` | 552 | 16.69 ms | 19.55 ms | 40 | 746 |
| 02 | `paper` | 697 | 16.68 ms | 20.15 ms | 46 | 1,108 |
| 03 | `neon` | 798 | 16.68 ms | 20.25 ms | 10 | 433 |
| 04 | `editorial` | 657 | 16.68 ms | 19.85 ms | 14 | 1,575 |
| 05 | `carousel` | 776 | 16.68 ms | 20.34 ms | 37 | 377 |
| 06 | `radial` | 656 | 16.69 ms | 20.49 ms | 24 | 434 |
| 07 | `hud` | 1,140 | 16.68 ms | 19.94 ms | 17 | 715 |
| 08 | `dashboard` | 756 | 16.68 ms | 19.92 ms | 30 | 1,816 |
| 09 | `player` | 857 | 16.68 ms | 19.52 ms | 16 | 501 |
| 10 | `keyboard` | 750 | 16.68 ms | 19.87 ms | 9 | 610 |
| 11 | `constellation` | 792 | 16.69 ms | 20.00 ms | 9 | 762 |
| 12 | `terminal` | 900 | 16.68 ms | 19.98 ms | 7 | 2,308 |
| 13 | `store` | 922 | 16.68 ms | 20.20 ms | 61 | 842 |
| 14 | `trophies` | 840 | 16.68 ms | 20.41 ms | 21 | 1,784 |
| 15 | `files` | 1,420 | 16.68 ms | 20.31 ms | 17 | 1,484 |
| 16 | `inventory` | 776 | 16.69 ms | 19.42 ms | 11 | 1,257 |
| 17 | `boot` | 1,168 | 16.68 ms | 20.00 ms | 63 | 827 |
| 18 | `settings` | 843 | 16.68 ms | 19.85 ms | 13 | 761 |
| 19 | `themes` | 9,463 | 16.68 ms | 20.76 ms | 11 | 1,198 |
| 20 | `components` | 14,895 | 16.68 ms | 21.02 ms | 74 | 2,438 |
| 21 | `toolbox` | 298 | 16.67 ms | 20.20 ms | 10 | 942 |

"Most draw calls" and "most shapes" are the peaks seen during that design's
tour. A frame over 16.7 ms here is the frame in which a picture was saved.
<!-- END:measured -->
