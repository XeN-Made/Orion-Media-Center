# Shared themes

Every `.theme` file in this folder shows up on the console in ORION's theme
browser: **Settings, Appearance, Browse themes**. The library beside the list
tries on the theme in focus, so a player sees it before choosing; Cross keeps
it in `/data/orion/themes/` and wears it from then on.

A theme is a short text file. Yours can be here too.

## The themes here

Four come from ORION itself. They are there to be worn, and to be copied:
each one shows a different amount of what a theme can change.

| File | What it shows |
| --- | --- |
| [ember-dusk.theme](ember-dusk.theme) | The smallest theme: ORION's look with other colours |
| [deep-tide.theme](deep-tide.theme) | Another background, and ORION's own pieces drawn another way (pill tabs, frosted bars) |
| [arcade-grid.theme](arcade-grid.theme) | Other shapes and type: glowing outlines, cut corners, capitals, quicker motion |
| [morning-paper.theme](morning-paper.theme) | A light theme: dark text on a pale page |

## Make one

1. Copy one of the files above, or
   [docs/themes/template.theme](../docs/themes/template.theme), which lists
   every key with a comment.
2. Give it a `name`. Every other key is optional: what you leave out comes
   from the theme named in `extends` (ORION when you name none).
3. Try it on your console: copy the file to `/data/orion/themes/`, then
   Settings, Appearance, Theme for every tab. A file ORION cannot read is
   skipped and `/data/orion/themes.txt` says why, with the line.
4. Or build it on the console: adjust the rows under Appearance and choose
   **Save as new theme**; the file it writes is in `/data/orion/themes/`.

[docs/ORION_THEMES.md](../docs/ORION_THEMES.md) explains the backgrounds, the
surface styles and every key.

## Share it

Open a pull request that adds your file to this folder.

- **Its file name is its name**: lowercase letters, digits and `-`, then
  `.theme`. "Nebula Noir" is `nebula-noir.theme`. A name a built-in theme or
  another shared theme has is taken.
- Fill in `name`, `author` (any name you like to go by) and a one-line
  `description`; they are what the browser lists.
- `extends` names a built-in theme (`orion`, `brutal`, `pixel`, ...), not
  another shared one: a player may not have that one.
- Only your own work. No names, logos or artwork of real products.
- A theme is colours, shapes and type. It cannot carry pictures or code.
- Run `python3 tools/gen-theme-index.py` and commit `index.tsv` with your
  file. If you cannot, say so in the pull request and it is done for you.

The tests read every file here (`make test-unit`), so a theme ORION cannot
wear does not get in. Once the pull request is merged, the theme is in the
browser on every console: no update of ORION is needed.
