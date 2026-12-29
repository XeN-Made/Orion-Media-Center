# ORION themes

Everything ORION Media Center looks like comes from a **theme file**: one
document that says what the sky is, what the glass is tinted with, how round
things are, which fonts and sounds to use. The themes ORION ships are theme
files too (`assets/themes/*.json` in the app folder), so a theme you write is
exactly the same kind of thing as the built-in ones.

A theme can be written two ways, with the same keys:

- **`.theme`**, made for writing by hand: `key = value` lines, a `[section]`
  for each group, and `#` comments. Start from
  [`template.theme`](themes/template.theme), which lists every key with what
  it does.
- **`.json`**, the format *Save as new theme* writes and the built-in themes
  use.

## Installing a theme

1. Save it as `<something>.theme` (or `.json`).
2. Copy it to the console's `/data/orion/themes/` (over FTP, for example).
3. Open ORION, press **R3** (or **Options** then *Settings*) and pick it in
   **Appearance > Theme for every tab** (or for one tab). Your themes are
   marked *(yours)*.

A file ORION cannot use is skipped, never fatal; the reason is written to
`/data/orion/themes.txt` (for a `.theme`, with the line it could not read).
Once every file can be used, ORION takes `themes.txt` away.

## Themes players shared

Settings, Appearance, **Browse themes** lists the themes in the repository's
[themes](../themes/) folder, with who made each one. Rest the focus on one and
the library beside the panel tries it on: its file (a few kilobytes of text)
is fetched and checked as any theme file is checked, and nothing is kept.
Circle, or moving on, puts your look back. Cross keeps the theme in
`/data/orion/themes/` and wears it. It is then one of yours: it stays without
a network, and *Theme for every tab* lists it.

The list comes from GitHub each time the page opens, so a theme added there
shows up on every console without an update of ORION. To add yours, open a
pull request with your `.theme` file: [themes/README.md](../themes/README.md)
has the few rules, and four themes to copy from.

## A theme for one tab

Every tab can wear a theme of its own. Open Settings on that tab and the
first row of **Appearance** is **Theme for <the tab>**; or go to **Settings >
Tabs**, pick the tab, then **Theme**. The rest of ORION keeps the main look,
**Theme for every tab** and the rows under it. A
Retro tab in Pixel, Favourites in gold: each is just a theme file, and a tab
set back to *Main theme* follows Appearance again.

## The .theme format

```ini
# nebula-noir.theme
name    = Nebula Noir        # shown in Settings; the id is made from it
extends = orion              # start from this theme, built-in or yours

[page]
background = galaxy
colors     = #000000 #02040b #3a1f6a #0a4a66

[palette]
accent  = #ffc94a            # labels, counts, the text cursor
primary = #ffc94a            # the selected tab, focused keys

[orion]
tabs          = plain
cover_corners = 28
```

- Keys before the first `[section]` are the theme's own: `name`, `id`,
  `author`, `description`, `family`, `extends`, `dark`.
- Each section is one group of the keys below: `[page]`, `[palette]`,
  `[shape]`, `[type]`, `[motion]`, `[orion]`.
- A comment is a line that starts with `#` (or `;` or `//`), or anything
  after ` # ` on a line. Colours like `#ffc94a` are never mistaken for one.
- `colors` and `params` are lists, by spaces or commas. `true`, `false` and
  numbers are themselves; anything else is text. Put text in quotes when it
  holds ` # ` (`author = "Ann # Bo"`).
- No `id`? It is made from `name`: *Nebula Noir* becomes `nebula-noir`.
- A key written twice keeps the later value.

You can also make one on the console: adjust the look in Settings, then
choose **Save as new theme** and give it a name. ORION writes the file to
`/data/orion/themes/<name>.json`, where you can copy it off, edit it and
share it. The same name again saves over that theme; any other name makes a
new one, with a number behind its file name where two names come to the same.

## The smallest theme

Every key except `id` and `name` is optional (in a `.theme`, only `name`).
What a theme leaves out comes from the theme it **extends** (ORION's own,
when it names none):

```ini
name = Gold Rush

[palette]
accent  = #ffc94a
primary = #ffc94a
```

or, as JSON:

```json
{
  "format": "orion-theme",
  "version": 1,
  "id": "gold-rush",
  "name": "Gold Rush",
  "palette": { "accent": "#ffc94a", "primary": "#ffc94a" }
}
```

## Every key

As JSON below; in a `.theme` each object is a `[section]`, and
[`template.theme`](themes/template.theme) is this same list in that form.

```json
{
  "format": "orion-theme",            // always this
  "version": 1,                       // the format version; ORION refuses newer ones
  "id": "nebula-noir",                // 1-40 of a-z 0-9 - _; unique among your themes
  "name": "Nebula Noir",              // shown in Settings, 1-40 characters
  "author": "you",
  "description": "One line about it",
  "family": "Galaxy glass",           // the design language it belongs to
  "extends": "orion",                 // start from this theme (built-in or yours)

  "page": {
    "background": "galaxy",           // see Backgrounds
    "colors": ["#000000", "#02040b", "#16285e", "#0a4a66"],
    "params": [0, 0, 0, 0],           // background-specific, see Backgrounds
    "color": "#04050d",               // the page behind everything
    "text": "#f3f1ff",                // text drawn straight on the page
    "text_muted": "#c9c6eec7"
  },

  "palette": {
    "surface": "#0d102466",           // panels and cards; alpha = glass opacity
    "surface_high": "#ffffff1f",      // tracks, chips, fields
    "text": "#f6f4ff",  "text_muted": "#ffffffad",
    "primary": "#a9b8ff", "on_primary": "#0b0b33",   // the selected tab, focused keys
    "secondary": "#ffffff1a", "on_secondary": "#ffffff",
    "accent": "#8fe3ff",              // labels, counts, the text cursor
    "outline": "#ffffff38", "focus": "#ffffff",
    "shadow": "#00000080", "light": "#ffffff7a",     // light = the glass rim
    "danger": "#e5484d", "success": "#30a46c", "warning": "#f5a524"
  },

  "shape": {
    "style": "glass",                 // see Surface styles
    "corner": "round",                // round, chamfer or pixel
    "radius": 100,                    // controls; 100 or more makes pills
    "radius_card": 26,                // panels and dialogs
    "border": 0, "button_border": -1, // -1: same as border
    "pill_chips": false, "pill_switches": true,
    "shadow_offset": 12, "shadow_blur": 36,
    "focus_width": 3, "focus_gap": 5,
    "underline_fields": false
  },

  "type": {
    "heading": "display",             // regular, semibold, display, mono, pixel, hand
    "label": "semibold",
    "caps": false,                    // labels in capitals
    "tracking": 0                     // extra space between label letters
  },

  "motion": {
    "omega": 16,                      // how fast things move; 60 or more snaps
    "damping": 1,                     // 1 settles, 0.5 bounces
    "sounds": "glass"                 // glass or paper
  },
  "dark": true,                       // light controller glyphs on a dark page

  "orion": {
    "clouds": 100,                    // 0-200 %: nebula clouds drifting behind glass
    "motion": true,                   // the background drifts
    "cover_corners": 22,              // 0-48: how round the covers are
    "tabs": "plain",                  // plain (home-screen text) or pills
    "focus_ring": "aurora",           // aurora (drifting colour) or theme
    "plates": "none",                 // bottom bars: none, outline or glass
    "badges": true,                   // GAME / HOMEBREW / MEDIA / PS4 banners
    "cover_rim": false                // a hairline of light around covers
  }
}
```

(The comments are for reading here; JSON itself has no comments, so leave
them out of your file.)

Colours are `#rrggbb`, or `#rrggbbaa` with an alpha. Numbers out of range are
clamped; values ORION does not know are ignored, and the extended theme's
value stays.

## Backgrounds

`page.background` picks one of the animated backdrops; `page.colors` are its
four colours.

| Name | What it is | Colours |
| --- | --- | --- |
| `galaxy` | A star field with a nebula (ORION's) | space, space, nebula, far nebula |
| `aurora` | Slow, warped colour clouds | base, base, clouds, clouds |
| `waves` | Layered ribbons | base, base, ribbons, ribbons |
| `bokeh` | Drifting soft discs | base, base, discs, discs |
| `gradient` | A gradient with a highlight; params 0-2 are its x, y and strength | top, bottom, highlight |
| `synthwave` | A neon floor and a sun | sky, horizon, lines, sun |
| `dots` | A dot matrix with a travelling pulse | base, base, dots |
| `vista` | Parallax ridges under a sky; param 0 is the scroll speed | sky, haze, far ridge, near ridge |
| `paper` | Warm paper with grain | paper, paper, light |
| `phosphor` | CRT glass | dark, glow |
| `none` | Only `page.color` | |

Choose the colours for how they look: words that would be lost where the
background is as bright (or as dark) as they are get a soft edge in
`page.color`, as strong as they need, and the background stays as you made it.
What it asks of a theme is that `page.text` and `page.text_muted` read well on
`page.color`.

## Surface styles

`shape.style` is most of what makes one design language different from
another: `flat`, `soft`, `hard`, `neumorphic`, `bevel`, `gloss`, `glass`
(ORION's: the blurred screen behind, tinted with `surface`), `outline`,
`glow`, `pixel` and `sketch`.

## Your look on top of a theme

The **Appearance** rows in Settings (background, sky, nebula, clouds, glass,
highlight, accent, corners) adjust whichever theme you picked, and are kept
in `/data/orion/theme.json`. Picking another theme starts those rows over
from it; until you leave Settings, going back to a theme you had adjusted
brings it back the way you left it. **Custom** in a row of colours stands for
a colour that is none of the named ones, the theme's own or one from your
file, and stepping back to it brings that colour back. While you are in those
rows (or on a tab's own page), Settings narrows to a panel at the side and the
library behind shows every change as you make it; a tab's page shows that tab.
*Save as new theme* turns the theme and your adjustments into one new theme
file. *Restore the ORION look* asks first when a look or a background
picture of yours would go.

## The built-in themes

`assets/themes/*.json` is generated from the kit's themes in
`src/ui/theme.cpp` by `tools/export-themes.sh`. After changing a theme there,
run the script and commit what it writes.
